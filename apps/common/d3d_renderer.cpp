#include "d3d_renderer.h"

#include <DirectXMath.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory_resource>
#include <stdexcept>
#include <string>

#include "shaders.h"

namespace garfield::platform {

// Layout muss zum cbuffer im Shader passen (16-Byte-Raster).
struct D3dRenderer::Constants {
    DirectX::XMFLOAT4X4 viewProjection;
    DirectX::XMFLOAT4X4 model;  // Modell -> Welt, nur für Bewegliches von der Einheit verschieden
    DirectX::XMFLOAT4X4 lightViewProjection;
    float tint[3];
    float cutHeight;
    float clipMin[3];
    std::uint32_t mode;
    float clipMax[3];
    float alphaCutoff;  // Texel darunter werden verworfen
    float shadowStrength;
    float shadowTexel;
    float padding[2];
};

namespace {

using Microsoft::WRL::ComPtr;

constexpr float kNearPlane = 20.0F;
constexpr float kFarPlane = 250000.0F;
constexpr float kFieldOfView = 65.0F;  // senkrecht, in Grad
constexpr DXGI_FORMAT kColorFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr unsigned kRetroLines = 448;  // Bildhöhe der PS2 in Europa
constexpr unsigned kShadowSize = 2048;
constexpr float kShadowHalfExtent = 7000.0F;  // Kantenlänge der Schattenkarte, halbiert
constexpr float kShadowDepth = 20000.0F;
constexpr float kShadowStrength = 0.42F;
constexpr float kFigureShadowStrength = 0.25F;  // Figuren nur leicht selbst verschatten

struct PostConstants {
    float sceneSize[2];
    float outputSize[2];
    float nearPlane;
    float farPlane;
    float tanHalfFov[2];
};
static_assert(sizeof(PostConstants) == 32);

enum Mode : std::uint32_t { kShaded = 0, kBaked = 1, kLines = 2, kTextured = 3 };

void check(HRESULT result, const char* what) {
    if (FAILED(result)) {
        throw std::runtime_error(std::string("Direct3D: ") + what + " fehlgeschlagen");
    }
}

template <std::size_t Size>
ComPtr<ID3DBlob> compile(const char (&source)[Size], const char* entry, const char* profile) {
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    const HRESULT result = D3DCompile(source, Size - 1, nullptr, nullptr, nullptr, entry, profile,
                                      D3DCOMPILE_WARNINGS_ARE_ERRORS, 0, &code, &errors);
    if (FAILED(result)) {
        throw std::runtime_error(errors ? static_cast<const char*>(errors->GetBufferPointer())
                                        : "Shader-Übersetzung fehlgeschlagen");
    }
    return code;
}

}  // namespace

D3dRenderer::D3dRenderer(HWND window, unsigned width, unsigned height) : width_(width), height_(height) {
    // Hardware zuerst, sonst der Software-Renderer WARP.
    HRESULT result = E_FAIL;
    for (const auto driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        result = D3D11CreateDevice(nullptr, driver, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device_,
                                   nullptr, &context_);
        if (SUCCEEDED(result)) {
            break;
        }
    }
    check(result, "Gerät erzeugen");

    if (window) {
        ComPtr<IDXGIDevice> dxgiDevice;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory> factory;
        check(device_.As(&dxgiDevice), "DXGI-Gerät");
        check(dxgiDevice->GetAdapter(&adapter), "Adapter");
        check(adapter->GetParent(IID_PPV_ARGS(&factory)), "Factory");

        DXGI_SWAP_CHAIN_DESC description{};
        description.BufferDesc.Width = width;
        description.BufferDesc.Height = height;
        description.BufferDesc.Format = kColorFormat;
        description.SampleDesc.Count = 1;
        description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        description.BufferCount = 2;
        description.OutputWindow = window;
        description.Windowed = TRUE;
        description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        check(factory->CreateSwapChain(device_.Get(), &description, &swapChain_), "Swap-Chain");
    }
    createTargets();
    createPipeline();
}

D3dRenderer::Target D3dRenderer::createTarget(unsigned width, unsigned height, DXGI_FORMAT format,
                                              unsigned samples) const {
    D3D11_TEXTURE2D_DESC description{};
    description.Width = width;
    description.Height = height;
    description.MipLevels = 1;
    description.ArraySize = 1;
    description.Format = format;
    description.SampleDesc.Count = samples;
    description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Target target;
    check(device_->CreateTexture2D(&description, nullptr, &target.texture), "Zieltextur");
    check(device_->CreateRenderTargetView(target.texture.Get(), nullptr, &target.render), "Render-Ziel");
    check(device_->CreateShaderResourceView(target.texture.Get(), nullptr, &target.view), "Zielansicht");
    return target;
}

void D3dRenderer::createTargets() {
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    if (swapChain_) {
        check(swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer_)), "Backbuffer");
        check(device_->CreateRenderTargetView(backBuffer_.Get(), nullptr, &backTarget_), "Render-Ziel");
    } else {
        const auto target = createTarget(width_, height_, kColorFormat, 1);
        backBuffer_ = target.texture;
        backTarget_ = target.render;
    }

    const unsigned samples = style_ == GraphicsStyle::Hd ? 4 : 1;
    sceneHeight_ = style_ == GraphicsStyle::Retro ? std::min(kRetroLines, height_) : height_;
    sceneWidth_ = std::max(1U, (width_ * sceneHeight_ + height_ / 2) / height_);
    scene_ = createTarget(sceneWidth_, sceneHeight_, kColorFormat, samples);
    resolved_ = samples > 1 ? createTarget(sceneWidth_, sceneHeight_, kColorFormat, 1) : Target{};
    occlusion_ = samples > 1 ? createTarget(std::max(1U, sceneWidth_ / 2), std::max(1U, sceneHeight_ / 2),
                                            DXGI_FORMAT_R8_UNORM, 1)
                             : Target{};

    // Typlos, damit die Tiefe auch gelesen werden kann (Umgebungsverdeckung).
    D3D11_TEXTURE2D_DESC description{};
    description.Width = sceneWidth_;
    description.Height = sceneHeight_;
    description.MipLevels = 1;
    description.ArraySize = 1;
    description.Format = DXGI_FORMAT_R32_TYPELESS;
    description.SampleDesc.Count = samples;
    description.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    check(device_->CreateTexture2D(&description, nullptr, &texture), "Tiefentextur");
    D3D11_DEPTH_STENCIL_VIEW_DESC depth{};
    depth.Format = DXGI_FORMAT_D32_FLOAT;
    depth.ViewDimension = samples > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS : D3D11_DSV_DIMENSION_TEXTURE2D;
    check(device_->CreateDepthStencilView(texture.Get(), &depth, &depth_), "Tiefenansicht");
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_FLOAT;
    view.ViewDimension = samples > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;
    depthView_.Reset();
    check(device_->CreateShaderResourceView(texture.Get(), &view, &depthView_), "Tiefe lesen");
}

void D3dRenderer::setStyle(GraphicsStyle style) {
    if (style != style_) {
        style_ = style;
        createTargets();
    }
}

void D3dRenderer::createPipeline() {
    const auto vertexCode = compile(kSceneShader, "vertexMain", "vs_5_0");
    const auto pixelCode = compile(kSceneShader, "pixelMain", "ps_5_0");
    check(device_->CreateVertexShader(vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), nullptr,
                                      &vertexShader_),
          "Vertex-Shader");
    check(device_->CreatePixelShader(pixelCode->GetBufferPointer(), pixelCode->GetBufferSize(), nullptr,
                                     &pixelShader_),
          "Pixel-Shader");
    const auto pixelShader = [this](const auto& source, const char* entry, ComPtr<ID3D11PixelShader>& shader) {
        const auto code = compile(source, entry, "ps_5_0");
        check(device_->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader),
              "Pixel-Shader");
    };
    pixelShader(kSceneShader, "shadowMain", shadowShader_);
    pixelShader(kPostShader, "copyMain", copyShader_);
    pixelShader(kPostShader, "occlusionMain", occlusionShader_);
    pixelShader(kPostShader, "compositeMain", compositeShader_);
    pixelShader(kPostShader, "retroMain", retroShader_);
    const auto postCode = compile(kPostShader, "vertexMain", "vs_5_0");
    check(device_->CreateVertexShader(postCode->GetBufferPointer(), postCode->GetBufferSize(), nullptr,
                                      &postVertex_),
          "Vertex-Shader");

    static_assert(sizeof(render::Vertex) == 24);
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    check(device_->CreateInputLayout(elements, 3, vertexCode->GetBufferPointer(),
                                     vertexCode->GetBufferSize(), &inputLayout_),
          "Eingabe-Layout");

    D3D11_BUFFER_DESC constants{};
    constants.ByteWidth = sizeof(Constants);
    constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    check(device_->CreateBuffer(&constants, nullptr, &constants_), "Konstantenpuffer");
    constants.ByteWidth = sizeof(PostConstants);
    check(device_->CreateBuffer(&constants, nullptr, &postConstants_), "Konstantenpuffer");

    // Schattenkarte mit gewöhnlicher Tiefe (nah = 0).
    D3D11_TEXTURE2D_DESC map{};
    map.Width = map.Height = kShadowSize;
    map.MipLevels = 1;
    map.ArraySize = 1;
    map.Format = DXGI_FORMAT_R32_TYPELESS;
    map.SampleDesc.Count = 1;
    map.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> shadow;
    check(device_->CreateTexture2D(&map, nullptr, &shadow), "Schattenkarte");
    D3D11_DEPTH_STENCIL_VIEW_DESC shadowDepth{};
    shadowDepth.Format = DXGI_FORMAT_D32_FLOAT;
    shadowDepth.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    check(device_->CreateDepthStencilView(shadow.Get(), &shadowDepth, &shadowDepth_), "Schattentiefe");
    D3D11_SHADER_RESOURCE_VIEW_DESC shadowView{};
    shadowView.Format = DXGI_FORMAT_R32_FLOAT;
    shadowView.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    shadowView.Texture2D.MipLevels = 1;
    check(device_->CreateShaderResourceView(shadow.Get(), &shadowView, &shadowView_), "Schattenansicht");

    D3D11_SAMPLER_DESC clamp{};
    clamp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    clamp.AddressU = clamp.AddressV = clamp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    clamp.MaxLOD = D3D11_FLOAT32_MAX;
    check(device_->CreateSamplerState(&clamp, &pointClamp_), "Sampler");
    clamp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    check(device_->CreateSamplerState(&clamp, &linearClamp_), "Sampler");
    clamp.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    clamp.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    check(device_->CreateSamplerState(&clamp, &compare_), "Sampler");

    // Umgekehrte Tiefe (nah = 1): hält die Präzision über die großen Entfernungen.
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_GREATER_EQUAL;
    check(device_->CreateDepthStencilState(&depth, &depthState_), "Tiefenzustand");

    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    check(device_->CreateDepthStencilState(&depth, &depthReadOnly_), "Tiefenzustand");

    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    check(device_->CreateDepthStencilState(&depth, &shadowState_), "Tiefenzustand");

    D3D11_BLEND_DESC blend{};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlendAlpha = D3D11_BLEND_ZERO;
    target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    check(device_->CreateBlendState(&blend, &alphaBlend_), "Blend-Zustand");

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_BACK;
    raster.FrontCounterClockwise = TRUE;  // so sind die Welten orientiert
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    check(device_->CreateRasterizerState(&raster, &cullBack_), "Rasterzustand");
    raster.CullMode = D3D11_CULL_NONE;
    check(device_->CreateRasterizerState(&raster, &cullNone_), "Rasterzustand");
    raster.SlopeScaledDepthBias = 1.5F;
    check(device_->CreateRasterizerState(&raster, &shadowRaster_), "Rasterzustand");

    std::pmr::monotonic_buffer_resource scratch;
    formats::RwTexture white(&scratch);
    formats::RwMipLevel level(&scratch);
    level.width = level.height = 1;
    level.pixels.push_back(0xFFFFFFFF);
    white.levels.push_back(std::move(level));
    white_ = createTexture(white);
}

ID3D11SamplerState* D3dRenderer::sampler(formats::RwAddressMode u, formats::RwAddressMode v) {
    // Nur HD filtert anisotrop; sonst bilinear wie auf der Konsole.
    const bool sharp = style_ == GraphicsStyle::Hd;
    auto& state = samplers_[{u, v, sharp}];
    if (!state) {
        const auto address = [](formats::RwAddressMode mode) {
            switch (mode) {
            case formats::RwAddressMode::Mirror:
                return D3D11_TEXTURE_ADDRESS_MIRROR;
            case formats::RwAddressMode::Clamp:
            case formats::RwAddressMode::Border:
                return D3D11_TEXTURE_ADDRESS_CLAMP;
            default:
                return D3D11_TEXTURE_ADDRESS_WRAP;
            }
        };
        D3D11_SAMPLER_DESC description{};
        description.Filter = sharp ? D3D11_FILTER_ANISOTROPIC : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        description.AddressU = address(u);
        description.AddressV = address(v);
        description.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        description.MaxAnisotropy = 16;
        description.MaxLOD = D3D11_FLOAT32_MAX;
        check(device_->CreateSamplerState(&description, &state), "Sampler");
    }
    return state.Get();
}

D3dRenderer::Texture D3dRenderer::createTexture(const formats::RwTexture& source) {
    D3D11_TEXTURE2D_DESC description{};
    description.Width = source.levels.at(0).width;
    description.Height = source.levels.at(0).height;
    description.ArraySize = 1;
    description.Format = kColorFormat;  // R im niederwertigsten Byte, wie in RwImage
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_IMMUTABLE;
    description.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    // Mipmaps aus der Datei übernehmen, soweit sie sich wie erwartet halbieren.
    std::vector<D3D11_SUBRESOURCE_DATA> data;
    UINT width = description.Width;
    UINT height = description.Height;
    for (const auto& level : source.levels) {
        if (level.width != width || level.height != height) {
            break;
        }
        data.push_back({level.pixels.data(), level.width * 4, 0});
        if (width == 1 && height == 1) {
            break;
        }
        width = width > 1 ? width / 2 : 1;
        height = height > 1 ? height / 2 : 1;
    }
    description.MipLevels = static_cast<UINT>(data.size());

    Texture texture;
    ComPtr<ID3D11Texture2D> resource;
    check(device_->CreateTexture2D(&description, data.data(), &resource), "Textur");
    check(device_->CreateShaderResourceView(resource.Get(), nullptr, &texture.view), "Texturansicht");
    texture.u = source.addressU;
    texture.v = source.addressV;
    return texture;
}

D3dRenderer::Mesh D3dRenderer::createMesh(const render::TriangleList& list) const {
    return {createBuffer(list.vertices), list.batches};
}

void D3dRenderer::drawMesh(const Mesh& mesh, const std::vector<Texture>& textures) {
    if (mesh.buffer.count == 0) {
        return;
    }
    const UINT stride = sizeof(render::Vertex);
    const UINT offset = 0;
    context_->IASetVertexBuffers(0, 1, mesh.buffer.handle.GetAddressOf(), &stride, &offset);
    for (const auto& batch : mesh.batches) {
        const Texture& texture = batch.texture == world::kNoTexture ? white_ : textures.at(batch.texture);
        context_->PSSetShaderResources(0, 1, texture.view.GetAddressOf());
        ID3D11SamplerState* state = sampler(texture.u, texture.v);
        context_->PSSetSamplers(0, 1, &state);
        context_->Draw(static_cast<UINT>(batch.count), static_cast<UINT>(batch.first));
    }
}

D3dRenderer::Buffer D3dRenderer::createBuffer(const std::vector<render::Vertex>& vertices) const {
    Buffer buffer;
    if (vertices.empty()) {
        return buffer;
    }
    D3D11_BUFFER_DESC description{};
    description.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(render::Vertex));
    description.Usage = D3D11_USAGE_IMMUTABLE;
    description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    const D3D11_SUBRESOURCE_DATA data{vertices.data(), 0, 0};
    check(device_->CreateBuffer(&description, &data, &buffer.handle), "Vertex-Puffer");
    buffer.count = static_cast<UINT>(vertices.size());
    return buffer;
}

std::size_t D3dRenderer::addLevel(const render::LevelGeometry& geometry, std::array<float, 3> tint) {
    LevelBuffers level;
    level.id = geometry.level;
    for (const auto& standIn : geometry.standIns) {
        level.standIns.push_back(
            {standIn.hiddenBy, createMesh(standIn.opaque), createMesh(standIn.translucent)});
    }
    level.world = createMesh(geometry.world);
    level.models = createMesh(geometry.models);
    level.worldTranslucent = createMesh(geometry.worldTranslucent);
    level.modelsTranslucent = createMesh(geometry.modelsTranslucent);
    for (const auto& item : geometry.pickups) {
        level.pickups.push_back({createMesh(item.opaque), createMesh(item.translucent)});
    }
    for (const auto& item : geometry.returns) {
        level.returns.push_back({createMesh(item.opaque), createMesh(item.translucent)});
    }
    for (const auto& item : geometry.movables) {
        level.movables.push_back({createMesh(item.opaque), createMesh(item.translucent)});
    }
    for (const auto& item : geometry.balls) {
        level.balls.push_back({createMesh(item.opaque), createMesh(item.translucent)});
    }
    for (const auto& piece : geometry.decor) {
        level.decor.push_back({piece.pivot, piece.axis, createMesh(piece.opaque), createMesh(piece.translucent)});
    }
    for (const auto& door : geometry.doors) {
        level.doors.push_back({door.hinge, createMesh(door.opaque), createMesh(door.translucent)});
    }
    level.collision = createBuffer(geometry.collisionLines);
    level.camera = createBuffer(geometry.cameraLines);
    level.markers = createBuffer(geometry.markerLines);
    level.textures.reserve(geometry.textures.size());
    for (const auto* texture : geometry.textures) {
        level.textures.push_back(createTexture(*texture));
    }
    level.bounds = geometry.houseBounds;
    level.tint = tint;
    levels_.push_back(std::move(level));
    return levels_.size() - 1;
}

void D3dRenderer::setFigureTextures(std::span<const formats::RwTexture* const> textures) {
    figureTextures_.clear();
    for (const auto* texture : textures) {
        figureTextures_.push_back(createTexture(*texture));
    }
}

void D3dRenderer::setFigure(const render::TriangleList& figure) { fill(figure_, figureCapacity_, figure); }

void D3dRenderer::fill(Mesh& mesh, UINT& capacity, const render::TriangleList& list) {
    mesh.batches = list.batches;
    mesh.buffer.count = static_cast<UINT>(list.vertices.size());
    if (list.vertices.empty()) {
        return;
    }
    if (mesh.buffer.count > capacity) {
        D3D11_BUFFER_DESC description{};
        description.ByteWidth = static_cast<UINT>(list.vertices.size() * sizeof(render::Vertex));
        description.Usage = D3D11_USAGE_DYNAMIC;
        description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        mesh.buffer.handle.Reset();
        check(device_->CreateBuffer(&description, nullptr, &mesh.buffer.handle), "dynamischer Puffer");
        capacity = mesh.buffer.count;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(context_->Map(mesh.buffer.handle.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Puffer füllen");
    std::memcpy(mapped.pData, list.vertices.data(), list.vertices.size() * sizeof(render::Vertex));
    context_->Unmap(mesh.buffer.handle.Get(), 0);
}

std::size_t D3dRenderer::addOverlayTexture(const formats::RwTexture& texture) {
    overlayTextures_.push_back(createTexture(texture));
    return overlayTextures_.size() - 1;
}

void D3dRenderer::updateOverlayTexture(std::size_t index, const formats::RwTexture& texture) {
    overlayTextures_.at(index) = createTexture(texture);
}

void D3dRenderer::upload(const Constants& constants) {
    context_->UpdateSubresource(constants_.Get(), 0, nullptr, &constants, 0, 0);
}

void D3dRenderer::resize(unsigned width, unsigned height) {
    if (!swapChain_ || width == 0 || height == 0) {
        return;
    }
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    backTarget_.Reset();
    backBuffer_.Reset();
    check(swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0), "Größe ändern");
    width_ = width;
    height_ = height;
    createTargets();
}

void D3dRenderer::drawBuffer(const Buffer& buffer) {
    if (buffer.count == 0) {
        return;
    }
    const UINT stride = sizeof(render::Vertex);
    const UINT offset = 0;
    context_->IASetVertexBuffers(0, 1, buffer.handle.GetAddressOf(), &stride, &offset);
    context_->Draw(buffer.count, 0);
}

void D3dRenderer::drawObjects(std::size_t index, const DrawOptions& options, const Frame& frame,
                              Constants& constants, bool translucent) {
    using namespace DirectX;
    const auto& level = levels_[index];
    const LevelState* state = index < frame.state.size() ? &frame.state[index] : nullptr;
    const auto part = [translucent](const auto& item) -> const Mesh& {
        return translucent ? item.translucent : item.opaque;
    };
    const auto place = [&](FXMMATRIX model) {
        XMStoreFloat4x4(&constants.model, model);
        upload(constants);
    };

    drawMesh(translucent ? level.modelsTranslucent : level.models, level.textures);
    for (std::size_t k = 0; k < level.pickups.size(); ++k) {
        if (state && k < state->pickupGone.size() && state->pickupGone[k]) {
            continue;
        }
        const auto offset = state && k < state->pickupOffsets.size() ? state->pickupOffsets[k] : core::Vec3{};
        const bool moved = offset.x != 0.0F || offset.y != 0.0F || offset.z != 0.0F;
        if (moved) {
            place(XMMatrixTranslation(offset.x, offset.y, offset.z));
        }
        drawMesh(part(level.pickups[k]), level.textures);
        if (moved) {
            place(XMMatrixIdentity());
        }
    }
    // Zurückgebrachtes steht massiv da, sobald erledigt; offene Zielorte schimmern als Silhouette.
    for (std::size_t k = 0; k < level.returns.size(); ++k) {
        const bool filled = state && k < state->returnFilled.size() && state->returnFilled[k];
        if (filled && !translucent) {
            drawMesh(level.returns[k].opaque, level.textures);
        } else if (!filled && translucent) {
            drawMesh(level.returns[k].translucent, level.textures);
        }
    }
    for (std::size_t k = 0; k < level.movables.size(); ++k) {
        const auto offset = state && k < state->movableOffsets.size() ? state->movableOffsets[k] : core::Vec3{};
        place(XMMatrixTranslation(offset.x, offset.y, offset.z));
        drawMesh(part(level.movables[k]), level.textures);
    }
    for (std::size_t k = 0; k < level.balls.size(); ++k) {
        const auto offset = state && k < state->ballOffsets.size() ? state->ballOffsets[k] : core::Vec3{};
        place(XMMatrixTranslation(offset.x, offset.y, offset.z));
        drawMesh(part(level.balls[k]), level.textures);
    }
    for (std::size_t k = 0; k < level.decor.size(); ++k) {
        const float angle = state && k < state->decorAngles.size() ? state->decorAngles[k] : 0.0F;
        const auto& piece = level.decor[k];
        place(XMMatrixTranslation(-piece.pivot.x, -piece.pivot.y, -piece.pivot.z) *
              XMMatrixRotationAxis(XMVectorSet(piece.axis.x, piece.axis.y, piece.axis.z, 0.0F),
                                   XMConvertToRadians(angle)) *
              XMMatrixTranslation(piece.pivot.x, piece.pivot.y, piece.pivot.z));
        drawMesh(part(piece), level.textures);
    }
    // Jede Tür um ihr Scharnier gedreht.
    for (std::size_t k = 0; options.doors && k < level.doors.size(); ++k) {
        const auto pose = state && k < state->doors.size() ? state->doors[k] : world::DoorPose{};
        if (!pose.present) {
            continue;
        }
        const auto& hinge = level.doors[k].hinge;
        // XMMatrixRotationY dreht wie core::Transform (positiv: +z nach +x).
        place(XMMatrixTranslation(-hinge.x, -hinge.y, -hinge.z) *
              XMMatrixRotationY(XMConvertToRadians(pose.angleDegrees)) *
              XMMatrixTranslation(hinge.x, hinge.y, hinge.z));
        drawMesh(part(level.doors[k]), level.textures);
    }
    place(XMMatrixIdentity());
}

void D3dRenderer::drawShadowMap(const DrawOptions& options, const Frame& frame, Constants& constants) {
    using namespace DirectX;
    const ShadowArea& area = *frame.shadows;
    // Fast senkrecht von oben: So liegt der Schatten unter den Dingen.
    const XMVECTOR toLight = XMVector3Normalize(XMVectorSet(0.28F, 1.0F, 0.34F, 0.0F));
    const XMMATRIX orientation = XMMatrixLookToRH(XMVectorZero(), XMVectorNegate(toLight), XMVectorSet(0, 0, 1, 0));
    XMFLOAT3 center{};
    XMStoreFloat3(&center, XMVector3Transform(XMVectorSet(area.center.x, area.center.y, area.center.z, 1.0F),
                                              orientation));
    // Auf ganze Texel runden, sonst flimmern die Ränder beim Laufen.
    const float texel = 2.0F * kShadowHalfExtent / static_cast<float>(kShadowSize);
    center.x = std::floor(center.x / texel) * texel;
    center.y = std::floor(center.y / texel) * texel;
    const XMMATRIX projection = XMMatrixOrthographicOffCenterRH(
        center.x - kShadowHalfExtent, center.x + kShadowHalfExtent, center.y - kShadowHalfExtent,
        center.y + kShadowHalfExtent, -center.z - kShadowDepth / 2.0F, -center.z + kShadowDepth / 2.0F);
    const XMMATRIX light = orientation * projection;
    XMStoreFloat4x4(&constants.lightViewProjection, light);

    ID3D11ShaderResourceView* none = nullptr;
    context_->PSSetShaderResources(1, 1, &none);
    context_->ClearDepthStencilView(shadowDepth_.Get(), D3D11_CLEAR_DEPTH, 1.0F, 0);
    context_->OMSetRenderTargets(0, nullptr, shadowDepth_.Get());
    context_->OMSetDepthStencilState(shadowState_.Get(), 0);
    context_->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    const D3D11_VIEWPORT viewport{0.0F, 0.0F, kShadowSize, kShadowSize, 0.0F, 1.0F};
    context_->RSSetViewports(1, &viewport);
    context_->RSSetState(shadowRaster_.Get());
    context_->PSSetShader(shadowShader_.Get(), nullptr, 0);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    Constants pass = constants;
    XMStoreFloat4x4(&pass.viewProjection, light);
    upload(pass);
    if (options.models && area.level < levels_.size()) {
        drawObjects(area.level, options, frame, pass, false);
    }
    drawMesh(figure_, figureTextures_);
}

void D3dRenderer::drawScene(const render::FlyCamera& camera, const DrawOptions& options, const Frame& frame) {
    using namespace DirectX;
    const auto eye = camera.position;
    const auto ahead = camera.forward();
    const auto view = XMMatrixLookToRH(XMVectorSet(eye.x, eye.y, eye.z, 1.0F),
                                       XMVectorSet(ahead.x, ahead.y, ahead.z, 0.0F),
                                       XMVectorSet(0.0F, 1.0F, 0.0F, 0.0F));
    const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
    // Nah und fern vertauscht ergibt die umgekehrte Tiefe.
    const auto projection =
        XMMatrixPerspectiveFovRH(XMConvertToRadians(kFieldOfView), aspect, kFarPlane, kNearPlane);

    Constants constants{};
    XMStoreFloat4x4(&constants.viewProjection, view * projection);
    XMStoreFloat4x4(&constants.model, XMMatrixIdentity());
    XMStoreFloat4x4(&constants.lightViewProjection, XMMatrixIdentity());
    constants.cutHeight = options.cutHeight;
    constants.shadowTexel = 1.0F / static_cast<float>(kShadowSize);
    for (int axis = 0; axis < 3; ++axis) {
        constants.clipMin[axis] = -1.0e9F;
        constants.clipMax[axis] = 1.0e9F;
    }

    context_->IASetInputLayout(inputLayout_.Get());
    context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
    context_->VSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context_->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());

    const bool shadows = style_ == GraphicsStyle::Hd && frame.shadows && options.colors != ColorMode::Tinted;
    if (shadows) {
        drawShadowMap(options, frame, constants);
    }

    const float background[] = {0.08F, 0.09F, 0.11F, 1.0F};
    context_->ClearRenderTargetView(scene_.render.Get(), background);
    context_->ClearDepthStencilView(depth_.Get(), D3D11_CLEAR_DEPTH, 0.0F, 0);
    context_->OMSetRenderTargets(1, scene_.render.GetAddressOf(), depth_.Get());
    context_->OMSetDepthStencilState(depthState_.Get(), 0);
    context_->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    const D3D11_VIEWPORT viewport{0.0F, 0.0F, static_cast<float>(sceneWidth_), static_cast<float>(sceneHeight_),
                                  0.0F, 1.0F};
    context_->RSSetViewports(1, &viewport);
    context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
    if (shadows) {
        context_->PSSetShaderResources(1, 1, shadowView_.GetAddressOf());
        context_->PSSetSamplers(1, 1, compare_.GetAddressOf());
    }

    // `lighten` mischt die Levelfarbe mit Weiß, damit sich Modelle von Wänden abheben.
    const auto prepare = [&](std::size_t index, Mode mode, bool clipToHouse, float lighten = 0.0F,
                             float alphaCutoff = 0.5F) {
        constexpr float margin = 400.0F;
        constexpr float open = 1.0e9F;
        const auto& level = levels_[index];
        const auto& b = level.bounds;
        for (std::size_t channel = 0; channel < level.tint.size(); ++channel) {
            constants.tint[channel] = level.tint[channel] + (1.0F - level.tint[channel]) * lighten;
        }
        constants.mode = mode;
        constants.alphaCutoff = alphaCutoff;
        constants.shadowStrength = shadows && frame.shadows->level == index ? kShadowStrength : 0.0F;
        const float low[] = {b.min.x - margin, b.min.y - margin, b.min.z - margin};
        const float high[] = {b.max.x + margin, b.max.y + margin, b.max.z + margin};
        for (int axis = 0; axis < 3; ++axis) {
            constants.clipMin[axis] = clipToHouse ? low[axis] : -open;
            constants.clipMax[axis] = clipToHouse ? high[axis] : open;
        }
        upload(constants);
    };

    const Mode surfaceMode = options.colors == ColorMode::Textured ? kTextured
                             : options.colors == ColorMode::Baked  ? kBaked
                                                                   : kShaded;

    // Zeichnet die Stellvertreter eines Levels, deren Ersatz gerade nicht zu sehen ist.
    const auto drawStandIns = [&](const LevelBuffers& level, bool translucent) {
        for (const auto& standIn : level.standIns) {
            bool replaced = false;
            for (std::size_t j = 0; j < levels_.size() && j < frame.visible.size(); ++j) {
                replaced = replaced || (frame.visible[j] && levels_[j].id == standIn.hiddenBy);
            }
            if (!replaced) {
                drawMesh(translucent ? standIn.translucent : standIn.opaque, level.textures);
            }
        }
    };

    for (std::size_t i = 0; i < levels_.size() && i < frame.visible.size(); ++i) {
        if (!frame.visible[i]) {
            continue;
        }
        const auto& level = levels_[i];
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->RSSetState(options.cullBackfaces ? cullBack_.Get() : cullNone_.Get());
        prepare(i, surfaceMode, options.hideScenery);
        drawMesh(level.world, level.textures);
        drawStandIns(level, false);
        if (options.models) {
            prepare(i, surfaceMode, options.hideScenery, 0.55F);
            drawObjects(i, options, frame, constants, false);
        }

        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        prepare(i, kLines, false);
        if (options.collision) {
            drawBuffer(level.collision);
        }
        if (options.cameraMesh) {
            drawBuffer(level.camera);
        }
        if (options.markers) {
            drawBuffer(level.markers);
        }
    }

    if (figure_.buffer.count > 0) {
        constants.tint[0] = 0.9F;
        constants.tint[1] = 0.6F;
        constants.tint[2] = 0.2F;
        constants.mode = surfaceMode;
        constants.alphaCutoff = 0.5F;
        constants.shadowStrength = shadows ? kFigureShadowStrength : 0.0F;
        for (int axis = 0; axis < 3; ++axis) {
            constants.clipMin[axis] = -1.0e9F;
            constants.clipMax[axis] = 1.0e9F;
        }
        upload(constants);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->RSSetState(cullNone_.Get());
        drawMesh(figure_, figureTextures_);
    }

    // Durchscheinendes zuletzt, über allem Deckenden und ohne in die Tiefe zu schreiben.
    context_->OMSetDepthStencilState(depthReadOnly_.Get(), 0);
    context_->OMSetBlendState(alphaBlend_.Get(), nullptr, 0xFFFFFFFF);
    context_->RSSetState(cullNone_.Get());
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (std::size_t i = 0; i < levels_.size() && i < frame.visible.size(); ++i) {
        if (!frame.visible[i]) {
            continue;
        }
        const auto& level = levels_[i];
        prepare(i, surfaceMode, options.hideScenery, 0.0F, 1.0F / 255.0F);
        drawMesh(level.worldTranslucent, level.textures);
        drawStandIns(level, true);
        if (options.models) {
            drawObjects(i, options, frame, constants, true);
        }
    }
}

void D3dRenderer::postProcess() {
    const float tanY = std::tan(DirectX::XMConvertToRadians(kFieldOfView) / 2.0F);
    const PostConstants post{{static_cast<float>(sceneWidth_), static_cast<float>(sceneHeight_)},
                             {static_cast<float>(width_), static_cast<float>(height_)},
                             kNearPlane,
                             kFarPlane,
                             {tanY * static_cast<float>(width_) / static_cast<float>(height_), tanY}};
    context_->UpdateSubresource(postConstants_.Get(), 0, nullptr, &post, 0, 0);
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    context_->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
    context_->OMSetDepthStencilState(nullptr, 0);
    context_->RSSetState(cullNone_.Get());
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(postVertex_.Get(), nullptr, 0);
    context_->PSSetConstantBuffers(0, 1, postConstants_.GetAddressOf());
    ID3D11SamplerState* samplers[] = {pointClamp_.Get(), linearClamp_.Get()};
    context_->PSSetSamplers(0, 2, samplers);

    const auto pass = [this](ID3D11RenderTargetView* target, unsigned width, unsigned height,
                             ID3D11PixelShader* shader, ID3D11ShaderResourceView* color,
                             ID3D11ShaderResourceView* occlusion, ID3D11ShaderResourceView* depth) {
        context_->OMSetRenderTargets(1, &target, nullptr);
        const D3D11_VIEWPORT viewport{0.0F, 0.0F, static_cast<float>(width), static_cast<float>(height),
                                      0.0F, 1.0F};
        context_->RSSetViewports(1, &viewport);
        context_->PSSetShader(shader, nullptr, 0);
        ID3D11ShaderResourceView* views[] = {color, occlusion, depth};
        context_->PSSetShaderResources(0, 3, views);
        context_->Draw(3, 0);
        // Lösen, damit dieselben Texturen wieder Ziel sein können.
        ID3D11ShaderResourceView* none[] = {nullptr, nullptr, nullptr};
        context_->PSSetShaderResources(0, 3, none);
        context_->OMSetRenderTargets(0, nullptr, nullptr);
    };

    switch (style_) {
    case GraphicsStyle::Original:
        pass(backTarget_.Get(), width_, height_, copyShader_.Get(), scene_.view.Get(), nullptr, nullptr);
        break;
    case GraphicsStyle::Retro:
        pass(backTarget_.Get(), width_, height_, retroShader_.Get(), scene_.view.Get(), nullptr, nullptr);
        break;
    case GraphicsStyle::Hd:
        context_->ResolveSubresource(resolved_.texture.Get(), 0, scene_.texture.Get(), 0, kColorFormat);
        pass(occlusion_.render.Get(), std::max(1U, sceneWidth_ / 2), std::max(1U, sceneHeight_ / 2),
             occlusionShader_.Get(), nullptr, nullptr, depthView_.Get());
        pass(backTarget_.Get(), width_, height_, compositeShader_.Get(), resolved_.view.Get(),
             occlusion_.view.Get(), nullptr);
        break;
    }
}

void D3dRenderer::drawOverlay(const render::Overlay& overlay) {
    using DirectX::XMStoreFloat4x4;
    if (overlay.quads().empty()) {
        return;
    }
    render::TriangleList list;
    list.vertices.reserve(overlay.quads().size() * 6);
    const float sx = 2.0F / static_cast<float>(width_);
    const float sy = 2.0F / static_cast<float>(height_);
    for (const auto& quad : overlay.quads()) {
        const auto corner = [&](float u, float v) {
            return render::Vertex{{(quad.x + u * quad.width) * sx - 1.0F, 1.0F - (quad.y + v * quad.height) * sy, 0.5F},
                                  quad.color,
                                  quad.u0 + u * (quad.u1 - quad.u0),
                                  quad.v0 + v * (quad.v1 - quad.v0)};
        };
        const std::size_t texture = quad.texture < overlayTextures_.size() ? quad.texture : world::kNoTexture;
        if (list.batches.empty() || list.batches.back().texture != texture) {
            list.batches.push_back({texture, list.vertices.size(), 0});
        }
        list.batches.back().count += 6;
        for (const auto& [u, v] : {std::pair{0.0F, 0.0F}, std::pair{1.0F, 0.0F}, std::pair{1.0F, 1.0F},
                                   std::pair{0.0F, 0.0F}, std::pair{1.0F, 1.0F}, std::pair{0.0F, 1.0F}}) {
            list.vertices.push_back(corner(u, v));
        }
    }
    fill(overlay_, overlayCapacity_, list);

    Constants constants{};
    XMStoreFloat4x4(&constants.viewProjection, DirectX::XMMatrixIdentity());
    XMStoreFloat4x4(&constants.model, DirectX::XMMatrixIdentity());
    XMStoreFloat4x4(&constants.lightViewProjection, DirectX::XMMatrixIdentity());
    constants.cutHeight = 1.0e9F;
    constants.mode = kTextured;
    constants.alphaCutoff = 1.0F / 255.0F;
    for (int axis = 0; axis < 3; ++axis) {
        constants.clipMin[axis] = -1.0e9F;
        constants.clipMax[axis] = 1.0e9F;
    }
    upload(constants);

    context_->OMSetRenderTargets(1, backTarget_.GetAddressOf(), nullptr);
    context_->OMSetBlendState(alphaBlend_.Get(), nullptr, 0xFFFFFFFF);
    const D3D11_VIEWPORT viewport{0.0F, 0.0F, static_cast<float>(width_), static_cast<float>(height_), 0.0F, 1.0F};
    context_->RSSetViewports(1, &viewport);
    context_->RSSetState(cullNone_.Get());
    context_->IASetInputLayout(inputLayout_.Get());
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
    context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
    context_->VSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context_->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    drawMesh(overlay_, overlayTextures_);
}

void D3dRenderer::draw(const render::FlyCamera& camera, const DrawOptions& options, const Frame& frame) {
    drawScene(camera, options, frame);
    postProcess();
    if (frame.overlay) {
        drawOverlay(*frame.overlay);
    }
}

void D3dRenderer::present() {
    if (swapChain_) {
        check(swapChain_->Present(1, 0), "Anzeige");
    }
}

void D3dRenderer::saveBitmap(const std::filesystem::path& path) {
    D3D11_TEXTURE2D_DESC description{};
    backBuffer_->GetDesc(&description);
    description.Usage = D3D11_USAGE_STAGING;
    description.BindFlags = 0;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    description.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> copy;
    check(device_->CreateTexture2D(&description, nullptr, &copy), "Kopiertextur");
    context_->CopyResource(copy.Get(), backBuffer_.Get());

    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(context_->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Textur lesen");

    const std::uint32_t pixelBytes = width_ * height_ * 4;
    BITMAPFILEHEADER file{};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    file.bfSize = file.bfOffBits + pixelBytes;
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(width_);
    info.biHeight = -static_cast<LONG>(height_);  // von oben nach unten
    info.biPlanes = 1;
    info.biBitCount = 32;

    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&info), sizeof(info));
    std::vector<std::uint32_t> row(width_);
    for (unsigned y = 0; y < height_; ++y) {
        std::memcpy(row.data(), static_cast<const char*>(mapped.pData) + std::size_t{y} * mapped.RowPitch,
                    std::size_t{width_} * 4);
        for (auto& pixel : row) {  // RGBA -> BGRA
            pixel = (pixel & 0xFF00FF00U) | ((pixel & 0xFFU) << 16) | ((pixel >> 16) & 0xFFU);
        }
        out.write(reinterpret_cast<const char*>(row.data()), static_cast<std::streamsize>(width_) * 4);
    }
    context_->Unmap(copy.Get(), 0);
    if (!out) {
        throw std::runtime_error("Bild konnte nicht geschrieben werden: " + path.string());
    }
}

}  // namespace garfield::platform

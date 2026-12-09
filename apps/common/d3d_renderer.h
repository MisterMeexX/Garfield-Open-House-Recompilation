#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "render/fly_camera.h"
#include "render/overlay.h"
#include "render/scene_builder.h"

namespace garfield::platform {

enum class ColorMode {
    Textured,  // Textur mal gebackene Beleuchtung
    Baked,     // nur gebackene Beleuchtung
    Tinted     // Levelfarbe mit Flächenschattierung
};

enum class GraphicsStyle {
    Original,  // wie die Daten es hergeben, ohne Zusätze
    Hd,        // 4x MSAA, Echtzeitschatten, Umgebungsverdeckung
    Retro      // 448 Zeilen, Dithering, weiches Röhrenbild
};

struct DrawOptions {
    ColorMode colors = ColorMode::Textured;
    bool cullBackfaces = true;
    bool hideScenery = true;  // alles außerhalb der Kollisionshülle ausblenden
    bool models = true;  // Objektmodelle (Möbel, Gegenstände)
    bool doors = true;   // Türmodelle
    bool collision = false;
    bool cameraMesh = false;
    bool markers = true;
    float cutHeight = 1.0e9F;  // alles darüber ausblenden
};

// Wo Schatten fallen: im Level mit diesem Index (Reihenfolge der addLevel-Aufrufe), rund um
// `center`. Nur dieses Level, sonst werfen Möbel durch Decken.
struct ShadowArea {
    std::size_t level = 0;
    core::Vec3 center;
};

// Veränderliches eines Levels, in der Reihenfolge seiner Listen. Fehlende Einträge gelten als
// geschlossene Tür bzw. nicht aufgehobener Gegenstand.
struct LevelState {
    std::vector<world::DoorPose> doors;
    std::vector<bool> pickupGone;      // aufgehoben oder noch nicht ausgegeben
    std::vector<bool> returnFilled;    // Gegenstand steht an seinem Platz
    std::vector<core::Vec3> movableOffsets;
    std::vector<core::Vec3> pickupOffsets;  // Aufziehfiguren laufen herum
    std::vector<core::Vec3> ballOffsets;    // Verschiebung der Bälle gegenüber der Ausgangslage
    std::vector<float> decorAngles;         // Grad, in der Reihenfolge von world::findDecor()
};
// Je Level, in der Reihenfolge der addLevel-Aufrufe.
using SceneState = std::vector<LevelState>;

struct Frame {
    std::span<const bool> visible;
    SceneState state;
    std::optional<ShadowArea> shadows;           // wirken nur im HD-Stil
    const render::Overlay* overlay = nullptr;    // Anzeige in Fensterpixeln
};

class D3dRenderer {
public:
    // `window` darf null sein, dann wird nur in eine Textur gerendert.
    D3dRenderer(HWND window, unsigned width, unsigned height);

    // Lädt ein Level auf die Grafikkarte; Rückgabe ist sein Index.
    std::size_t addLevel(const render::LevelGeometry& geometry, std::array<float, 3> tint);

    // Texturen der bewegten Figuren, einmal beim Start.
    void setFigureTextures(std::span<const formats::RwTexture* const> textures);
    // Die Figuren dieses Bildes in Weltkoordinaten; eine leere Liste blendet sie aus.
    void setFigure(const render::TriangleList& figure);

    // Bild für die Anzeige; Rückgabe ist die Nummer für render::Quad::texture.
    std::size_t addOverlayTexture(const formats::RwTexture& texture);
    // Tauscht ein solches Bild aus, etwa das nächste eines Videos.
    void updateOverlayTexture(std::size_t index, const formats::RwTexture& texture);

    void setStyle(GraphicsStyle style);
    GraphicsStyle style() const { return style_; }

    void resize(unsigned width, unsigned height);
    unsigned width() const { return width_; }
    unsigned height() const { return height_; }
    void draw(const render::FlyCamera& camera, const DrawOptions& options, const Frame& frame);
    void present();
    void saveBitmap(const std::filesystem::path& path);

private:
    struct Buffer {
        Microsoft::WRL::ComPtr<ID3D11Buffer> handle;
        UINT count = 0;
    };
    struct Texture {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        formats::RwAddressMode u{};
        formats::RwAddressMode v{};
    };
    struct Mesh {
        Buffer buffer;
        std::vector<render::Batch> batches;
    };
    struct Door {
        core::Vec3 hinge;
        Mesh opaque, translucent;
    };
    struct Item {
        Mesh opaque, translucent;
    };
    struct Decor {
        core::Vec3 pivot;
        core::Vec3 axis;
        Mesh opaque, translucent;
    };
    struct StandIn {
        int hiddenBy = 0;
        Mesh opaque, translucent;
    };
    struct LevelBuffers {
        int id = 0;
        Mesh world, models, worldTranslucent, modelsTranslucent;
        std::vector<Door> doors;
        std::vector<Item> pickups;
        std::vector<Item> returns;
        std::vector<Item> movables;
    std::vector<Item> balls;
    std::vector<Decor> decor;
        std::vector<StandIn> standIns;
        Buffer collision, camera, markers;
        std::vector<Texture> textures;
        render::Bounds bounds;
        std::array<float, 3> tint{};
    };
    // Eine Textur, in die gezeichnet und aus der gelesen wird.
    struct Target {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> render;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    };
    struct Constants;

    Buffer createBuffer(const std::vector<render::Vertex>& vertices) const;
    Mesh createMesh(const render::TriangleList& list) const;
    Texture createTexture(const formats::RwTexture& source);
    Target createTarget(unsigned width, unsigned height, DXGI_FORMAT format, unsigned samples) const;
    ID3D11SamplerState* sampler(formats::RwAddressMode u, formats::RwAddressMode v);
    void drawMesh(const Mesh& mesh, const std::vector<Texture>& textures);
    void createPipeline();
    void createTargets();
    void drawBuffer(const Buffer& buffer);
    // Füllt einen jedes Bild neu beschriebenen Puffer und vergrößert ihn bei Bedarf.
    void fill(Mesh& mesh, UINT& capacity, const render::TriangleList& list);
    void upload(const Constants& constants);

    // Deckendes eines Levels: Möbel, Gegenstände, Türen (für Bild und Schattenkarte).
    void drawObjects(std::size_t index, const DrawOptions& options, const Frame& frame, Constants& constants,
                     bool translucent);
    void drawShadowMap(const DrawOptions& options, const Frame& frame, Constants& constants);
    void drawScene(const render::FlyCamera& camera, const DrawOptions& options, const Frame& frame);
    void postProcess();
    void drawOverlay(const render::Overlay& overlay);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain> swapChain_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> backTarget_;

    Target scene_;      // Szenenbild, ggf. mehrfach abgetastet
    Target resolved_;   // dasselbe ohne Mehrfachabtastung (nur bei MSAA)
    Target occlusion_;  // halbe Auflösung
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> depthView_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> shadowDepth_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shadowView_;

    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthState_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depthReadOnly_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> shadowState_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> alphaBlend_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> cullBack_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> cullNone_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> shadowRaster_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shadowShader_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> postVertex_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> copyShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> occlusionShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> compositeShader_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> retroShader_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> postConstants_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> pointClamp_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> linearClamp_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> compare_;
    std::map<std::tuple<formats::RwAddressMode, formats::RwAddressMode, bool>,
             Microsoft::WRL::ComPtr<ID3D11SamplerState>>
        samplers_;
    Texture white_;  // für Flächen ohne Textur
    std::vector<LevelBuffers> levels_;
    Mesh figure_;  // dynamisch, jedes Bild neu gefüllt
    UINT figureCapacity_ = 0;
    std::vector<Texture> figureTextures_;
    Mesh overlay_;
    UINT overlayCapacity_ = 0;
    std::vector<Texture> overlayTextures_;
    GraphicsStyle style_ = GraphicsStyle::Original;
    unsigned width_ = 0;
    unsigned height_ = 0;
    unsigned sceneWidth_ = 0;
    unsigned sceneHeight_ = 0;
};

}  // namespace garfield::platform

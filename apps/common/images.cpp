#include "images.h"

#include <windows.h>

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace garfield::platform {

std::optional<formats::RwTexture> decodePng(std::span<const std::byte> data, std::pmr::memory_resource* memory) {
    using Microsoft::WRL::ComPtr;
    // Jeder Aufruf zählt seine eigene Initialisierung mit und gibt sie wieder frei.
    const struct Com {
        bool initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        ~Com() {
            if (initialized) {
                CoUninitialize();
            }
        }
    } com;

    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    // WIC liest nur; die Signatur verlangt trotzdem einen veränderbaren Zeiger.
    auto* bytes = const_cast<BYTE*>(reinterpret_cast<const BYTE*>(data.data()));
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(bytes, static_cast<DWORD>(data.size()))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr,
                                     0.0, WICBitmapPaletteTypeCustom))) {
        return std::nullopt;
    }
    UINT width = 0;
    UINT height = 0;
    if (FAILED(converter->GetSize(&width, &height)) || width == 0 || height == 0 || width > 2048 || height > 2048) {
        return std::nullopt;
    }
    formats::RwMipLevel level(memory);
    level.width = width;
    level.height = height;
    level.pixels.resize(std::size_t{width} * height);
    if (FAILED(converter->CopyPixels(nullptr, width * 4, width * height * 4,
                                     reinterpret_cast<BYTE*>(level.pixels.data())))) {
        return std::nullopt;
    }
    formats::RwTexture texture(memory);
    texture.addressU = formats::RwAddressMode::Clamp;
    texture.addressV = formats::RwAddressMode::Clamp;
    texture.levels.push_back(std::move(level));
    return texture;
}

}  // namespace garfield::platform

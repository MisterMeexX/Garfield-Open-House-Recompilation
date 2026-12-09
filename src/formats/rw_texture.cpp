#include "formats/rw_texture.h"

#include <array>
#include <string_view>

#include "formats/rw_stream.h"

namespace garfield::formats {
namespace {

constexpr std::uint32_t kMaxSize = 4096;  // Schutz gegen beschädigte Daten

RwMipLevel readImage(std::span<const std::byte> data, std::pmr::memory_resource* memory) {
    RwChunkReader chunks(data);
    core::ByteReader header(chunks.expect(RwChunkType::Struct).data);
    RwMipLevel level(memory);
    level.width = header.read<std::uint32_t>();
    level.height = header.read<std::uint32_t>();
    const auto depth = header.read<std::uint32_t>();
    const std::size_t stride = header.read<std::uint32_t>();  // Bytes je Zeile, ggf. aufgefüllt

    if (level.width == 0 || level.height == 0 || level.width > kMaxSize || level.height > kMaxSize) {
        throw core::FormatError("RenderWare: ungültige Bildgröße");
    }
    if (depth != 8 && depth != 32) {
        throw core::FormatError("RenderWare: nicht unterstützte Farbtiefe");
    }
    const std::size_t rowBytes = std::size_t{level.width} * (depth / 8);
    if (stride < rowBytes) {
        throw core::FormatError("RenderWare: Zeilenlänge passt nicht zum Bild");
    }

    // Auf den Struct-Chunk folgen die Rohdaten: Pixel, bei 8 Bit danach die Palette.
    auto& raw = chunks.raw();
    const auto pixels = raw.bytes(stride * level.height);

    std::array<std::uint32_t, 256> palette{};
    if (depth == 8) {
        for (auto& color : palette) {
            color = raw.read<std::uint32_t>();
        }
    }

    level.pixels.reserve(std::size_t{level.width} * level.height);
    for (std::uint32_t y = 0; y < level.height; ++y) {
        core::ByteReader row(pixels.subspan(y * stride, rowBytes));
        for (std::uint32_t x = 0; x < level.width; ++x) {
            level.pixels.push_back(depth == 8 ? palette[row.read<std::uint8_t>()] : row.read<std::uint32_t>());
        }
    }
    return level;
}

void readTextureChunk(std::span<const std::byte> data, RwTexture& texture) {
    RwChunkReader chunks(data);
    core::ByteReader header(chunks.expect(RwChunkType::Struct).data);
    const auto flags = header.read<std::uint32_t>();  // Filter, Adressierung U und V
    const auto address = [](std::uint32_t value) {
        return value >= 2 && value <= 4 ? static_cast<RwAddressMode>(value) : RwAddressMode::Wrap;
    };
    texture.addressU = address((flags >> 8) & 0xF);
    texture.addressV = address((flags >> 12) & 0xF);

    const auto name = chunks.expect(RwChunkType::String).data;
    const std::string_view text(reinterpret_cast<const char*>(name.data()), name.size());
    texture.name = text.substr(0, text.find('\0'));
}

}  // namespace

std::pmr::vector<RwTexture> parseRwTextures(std::span<const std::byte> file, std::pmr::memory_resource* memory) {
    std::pmr::vector<RwTexture> textures(memory);
    const auto dictionary = RwChunkReader(file).find(RwChunkType::TextureDictionary);
    if (!dictionary) {
        return textures;
    }

    // Der Inhalt mischt rohe Zahlen und Chunks.
    RwChunkReader chunks(dictionary->data);
    const auto count = chunks.raw().read<std::uint16_t>();
    chunks.raw().read<std::uint16_t>();  // in allen Dateien 1
    textures.reserve(count);
    for (std::uint16_t i = 0; i < count; ++i) {
        RwTexture texture(memory);
        const auto levels = chunks.raw().read<std::uint32_t>();
        if (levels == 0 || levels > 16) {
            throw core::FormatError("RenderWare: ungültige Mipmap-Anzahl");
        }
        texture.levels.reserve(levels);
        for (std::uint32_t level = 0; level < levels; ++level) {
            texture.levels.push_back(readImage(chunks.expect(RwChunkType::Image).data, memory));
        }
        readTextureChunk(chunks.expect(RwChunkType::Texture).data, texture);
        textures.push_back(std::move(texture));
    }
    return textures;
}

}  // namespace garfield::formats

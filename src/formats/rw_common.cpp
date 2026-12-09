#include "formats/rw_common.h"

#include <string_view>

#include "formats/rw_stream.h"

namespace garfield::formats {
namespace {

std::pmr::string readTextureName(RwChunkReader& chunks, std::pmr::memory_resource* memory) {
    const auto texture = chunks.find(RwChunkType::Texture);
    if (!texture) {
        return std::pmr::string(memory);
    }
    RwChunkReader inner(texture->data);
    inner.expect(RwChunkType::Struct);
    const auto name = inner.expect(RwChunkType::String).data;
    const std::string_view text(reinterpret_cast<const char*>(name.data()), name.size());
    return std::pmr::string(text.substr(0, text.find('\0')), memory);
}

void readMaterial(std::span<const std::byte> material, RwMaterialList& out, std::pmr::memory_resource* memory) {
    RwChunkReader chunks(material);
    core::ByteReader header(chunks.expect(RwChunkType::Struct).data);
    header.read<std::uint32_t>();  // Flags
    out.colors.push_back(header.read<std::uint32_t>());
    out.textureNames.push_back(readTextureName(chunks, memory));
}

}  // namespace

std::uint32_t rwTexCoordSets(std::uint32_t format) {
    const std::uint32_t explicitCount = (format >> 16) & 0xFF;
    if (explicitCount != 0) {
        return explicitCount;
    }
    return (format & kRwTextured2) ? 2 : (format & kRwTextured) ? 1 : 0;
}

RwMaterialList readMaterialList(std::span<const std::byte> list, std::pmr::memory_resource* memory) {
    RwChunkReader chunks(list);
    core::ByteReader indices(chunks.expect(RwChunkType::Struct).data);
    const auto count = indices.read<std::uint32_t>();
    if (count > indices.remaining() / sizeof(std::int32_t)) {
        throw core::FormatError("RenderWare: ungültige Materialanzahl");
    }
    RwMaterialList materials(memory);
    materials.textureNames.reserve(count);
    materials.colors.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto reference = indices.read<std::int32_t>();
        if (reference < 0) {  // neues Material folgt als eigener Chunk
            readMaterial(chunks.expect(RwChunkType::Material).data, materials, memory);
        } else if (static_cast<std::uint32_t>(reference) < i) {
            // Der pmr-Vektor reicht seine Speicherressource selbst an die Kopie weiter.
            materials.textureNames.emplace_back(materials.textureNames[static_cast<std::size_t>(reference)]);
            materials.colors.push_back(materials.colors[static_cast<std::size_t>(reference)]);
        } else {
            throw core::FormatError("RenderWare: ungültiger Materialverweis");
        }
    }
    return materials;
}

}  // namespace garfield::formats

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "core/byte_reader.h"
#include "core/error.h"

namespace garfield::formats {

// Library-ID von RenderWare 3.5.0.0, wie sie alle Assets des Spiels tragen.
inline constexpr std::uint32_t kRwVersion35 = 0x1400FFFF;

enum class RwChunkType : std::uint32_t {
    Struct = 0x01,
    String = 0x02,
    Extension = 0x03,
    Texture = 0x06,
    Material = 0x07,
    MaterialList = 0x08,
    AtomicSector = 0x09,
    PlaneSector = 0x0A,
    World = 0x0B,
    Spline = 0x0C,
    FrameList = 0x0E,
    Geometry = 0x0F,
    Clump = 0x10,
    Atomic = 0x14,
    GeometryList = 0x1A,
    Animation = 0x1B,
    Image = 0x18,
    TextureDictionary = 0x23,
    Skin = 0x116,
    HAnim = 0x11E,
};

struct RwChunk {
    RwChunkType type{};
    std::span<const std::byte> data;
};

// Läuft über die aufeinanderfolgenden Chunks eines Speicherbereichs.
class RwChunkReader {
public:
    explicit RwChunkReader(std::span<const std::byte> data) : reader_(data) {}

    std::optional<RwChunk> next() {
        if (reader_.remaining() == 0) {
            return std::nullopt;
        }
        const auto type = static_cast<RwChunkType>(reader_.read<std::uint32_t>());
        const auto size = reader_.read<std::uint32_t>();
        if (reader_.read<std::uint32_t>() != kRwVersion35) {
            throw core::FormatError("RenderWare: nicht unterstützte Version");
        }
        return RwChunk{type, reader_.bytes(size)};
    }

    // Nächster Chunk, der vom angegebenen Typ sein muss.
    RwChunk expect(RwChunkType type) {
        const auto chunk = next();
        if (!chunk || chunk->type != type) {
            throw core::FormatError("RenderWare: erwarteter Chunk fehlt");
        }
        return *chunk;
    }

    // Überspringt Chunks bis zum ersten vom angegebenen Typ.
    std::optional<RwChunk> find(RwChunkType type) {
        while (const auto chunk = next()) {
            if (chunk->type == type) {
                return chunk;
            }
        }
        return std::nullopt;
    }

    // Zugriff auf Daten, die ohne Chunk-Kopf zwischen den Chunks liegen.
    core::ByteReader& raw() { return reader_; }

private:
    core::ByteReader reader_;
};

}  // namespace garfield::formats

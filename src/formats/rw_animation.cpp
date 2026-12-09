#include "formats/rw_animation.h"

#include <cstdint>

#include "formats/rw_stream.h"

namespace garfield::formats {
namespace {

constexpr std::uint32_t kAnimationVersion = 0x100;
constexpr std::uint32_t kStandardScheme = 1;
// Zeit, Quaternion, Verschiebung und Byte-Abstand zum vorigen Schlüsselbild desselben Knochens.
constexpr std::size_t kKeyFrameSize = 36;

}  // namespace

RwAnimation parseRwAnimation(std::span<const std::byte> file, std::size_t nodes, std::pmr::memory_resource* memory) {
    const auto chunk = RwChunkReader(file).find(RwChunkType::Animation);
    if (!chunk) {
        throw core::FormatError("RenderWare: Datei enthält keine Animation");
    }
    core::ByteReader reader(chunk->data);
    if (reader.read<std::uint32_t>() != kAnimationVersion || reader.read<std::uint32_t>() != kStandardScheme) {
        throw core::FormatError("RenderWare: unbekanntes Animationsschema");
    }
    const std::size_t count = reader.read<std::uint32_t>();
    reader.read<std::uint32_t>();  // Flags
    RwAnimation animation(memory);
    animation.duration = reader.read<float>();
    if (nodes == 0 || count < nodes || count > reader.remaining() / kKeyFrameSize) {
        throw core::FormatError("RenderWare: Animation passt nicht zum Skelett");
    }

    animation.tracks.resize(nodes);
    std::vector<std::size_t> nodeOf(count);
    for (std::size_t i = 0; i < count; ++i) {
        RwKeyFrame key;
        key.time = reader.read<float>();
        key.rotation.x = reader.read<float>();
        key.rotation.y = reader.read<float>();
        key.rotation.z = reader.read<float>();
        key.rotation.w = reader.read<float>();
        key.translation = reader.readVec3();
        const std::size_t previous = reader.read<std::uint32_t>() / kKeyFrameSize;
        // Die ersten Bilder gehören der Reihe nach zu den Knochen, alle weiteren verweisen zurück.
        if (i >= nodes && previous >= i) {
            throw core::FormatError("RenderWare: Schlüsselbild verweist nach vorn");
        }
        nodeOf[i] = i < nodes ? i : nodeOf[previous];
        animation.tracks[nodeOf[i]].push_back(key);
    }
    return animation;
}

}  // namespace garfield::formats

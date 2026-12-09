#include "formats/rw_spline.h"

#include <cstdint>

#include "formats/rw_stream.h"

namespace garfield::formats {
namespace {

constexpr std::size_t kUnused = 32;  // vor der Punktzahl, in den Spieldaten durchgehend null
constexpr std::uint32_t kClosedBSpline = 2;

}  // namespace

RwSpline parseRwSpline(std::span<const std::byte> data) {
    RwChunkReader chunks(data);
    const auto chunk = chunks.find(RwChunkType::Spline);
    if (!chunk) {
        throw core::FormatError("RenderWare: kein Spline");
    }
    core::ByteReader reader(chunk->data);
    reader.bytes(kUnused);
    const auto count = reader.read<std::uint32_t>();
    const auto type = reader.read<std::uint32_t>();
    if (count < 4 || count > reader.remaining() / 12) {
        throw core::FormatError("RenderWare: unplausible Spline-Länge");
    }
    RwSpline spline;
    spline.closed = type == kClosedBSpline;
    spline.points.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        spline.points.push_back(reader.readVec3());
    }
    return spline;
}

}  // namespace garfield::formats

#include "formats/vag.h"

#include <algorithm>
#include <array>

#include "core/byte_reader.h"
#include "core/error.h"

namespace garfield::formats {
namespace {

constexpr std::size_t kHeaderSize = 48;
constexpr std::size_t kBlockSize = 16;
constexpr std::uint8_t kEndWithoutSound = 7;  // Flag des Abschlussblocks

// Vorhersagefilter der PlayStation, in Vierundsechzigsteln.
constexpr std::array<std::array<int, 2>, 5> kFilters{{{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}}};

std::uint32_t bigEndian(core::ByteReader& reader) {
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
        value = (value << 8) | reader.read<std::uint8_t>();
    }
    return value;
}

}  // namespace

Sound decodeVag(std::span<const std::byte> file) {
    core::ByteReader reader(file);
    if (file.size() < kHeaderSize || bigEndian(reader) != 0x56414770) {  // "VAGp"
        throw core::FormatError("VAG: kein gültiger Kopf");
    }
    reader.bytes(8);  // Version, frei
    const std::size_t size = std::min<std::size_t>(bigEndian(reader), file.size() - kHeaderSize);
    Sound sound;
    sound.sampleRate = bigEndian(reader);
    if (sound.sampleRate == 0) {
        throw core::FormatError("VAG: Abtastrate fehlt");
    }
    reader.bytes(kHeaderSize - 20);  // frei und Name

    sound.samples.reserve(size / kBlockSize * 28);
    int previous = 0;
    int before = 0;
    for (std::size_t block = 0; block + kBlockSize <= size; block += kBlockSize) {
        const auto predictor = reader.read<std::uint8_t>();
        const auto flags = reader.read<std::uint8_t>();
        const auto data = reader.bytes(kBlockSize - 2);
        if (flags == kEndWithoutSound) {
            break;
        }
        const auto& filter = kFilters[std::min<std::size_t>(predictor >> 4, kFilters.size() - 1)];
        const int shift = predictor & 0x0F;
        for (std::size_t i = 0; i < data.size() * 2; ++i) {
            const auto byte = static_cast<std::uint8_t>(data[i / 2]);
            const auto nibble = static_cast<std::uint16_t>(((i % 2 ? byte >> 4 : byte) & 0x0F) << 12);
            const int value = (static_cast<std::int16_t>(nibble) >> shift) +
                              (previous * filter[0] + before * filter[1]) / 64;
            before = previous;
            previous = std::clamp(value, -32768, 32767);
            sound.samples.push_back(static_cast<std::int16_t>(previous));
        }
    }
    return sound;
}

}  // namespace garfield::formats

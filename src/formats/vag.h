#pragma once

// Ton im VAG-Format der PlayStation 2 (4-Bit-ADPCM, mono).

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace garfield::formats {

struct Sound {
    std::uint32_t sampleRate = 0;
    std::vector<std::int16_t> samples;
};

// Wirft FormatError, wenn der Kopf nicht zu einer VAG-Datei passt.
Sound decodeVag(std::span<const std::byte> file);

}  // namespace garfield::formats

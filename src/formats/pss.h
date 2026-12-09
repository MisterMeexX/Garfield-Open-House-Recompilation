#pragma once

// Videos der PlayStation 2 (.PSS): ein MPEG-2-Programmstrom mit einer Bildspur und je Sprache einer
// unkomprimierten Tonspur.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace garfield::formats {

struct PssStreams {
    std::vector<std::uint8_t> video;  // MPEG-2-Elementarstrom
    std::uint32_t sampleRate = 0;
    std::uint16_t channels = 0;
    std::vector<std::int16_t> samples;  // je Abtastzeitpunkt ein Wert pro Kanal nacheinander
    int tracks = 0;                     // Anzahl der Tonspuren in der Datei
};

// `track` wählt die Tonspur; fehlt sie, gilt die erste. Wirft FormatError, wenn keine Bildspur da ist.
PssStreams demuxPss(std::span<const std::byte> file, int track);

}  // namespace garfield::formats

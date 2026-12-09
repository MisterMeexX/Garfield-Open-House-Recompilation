#pragma once

// Sprachaufnahmen (DATA/AUDIO/SPEECH/*.BIN): VAG-Dateien hintereinander, jede an einer
// 2048-Byte-Grenze. Der Name im VAG-Kopf ist der, den die .spc-Datei einer Textnummer zuordnet.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "formats/vag.h"

namespace garfield::formats {

class SpeechArchive {
public:
    // Liest nur die Köpfe; die Datei bleibt auf der Platte.
    static SpeechArchive open(const std::filesystem::path& file);

    std::size_t size() const { return clips_.size(); }
    bool contains(std::string_view name) const { return find(name) != nullptr; }
    // Dekodiert die Aufnahme `name`; leer, wenn es sie nicht gibt.
    Sound load(std::string_view name) const;

private:
    struct Clip {
        std::string name;
        std::uint64_t offset = 0;
        std::uint64_t length = 0;
    };

    const Clip* find(std::string_view name) const;

    std::filesystem::path file_;
    std::vector<Clip> clips_;
};

}  // namespace garfield::formats

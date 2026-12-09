#pragma once

// Liest das Dateisystem einer CD-Abbildung: .iso mit 2048 Byte je Sektor, Rohabbilder (.bin) mit
// 2352 Byte (Mode 1 oder Mode 2 Form 1) und .cue-Dateien, die auf ein solches Abbild zeigen.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace garfield::formats {

struct IsoFile {
    std::string path;  // relativ, mit '/', ohne Versionsnummer, etwa "DATA/AUDIO/MUSIC/GF.VAG"
    std::uint32_t sector = 0;
    std::uint32_t size = 0;
};

class IsoImage {
public:
    // Wirft core::FormatError, wenn die Datei kein lesbares ISO-9660-Abbild ist. Namen, die aus
    // dem Zielordner herausführen könnten, werden abgelehnt.
    static IsoImage open(const std::filesystem::path& file);

    const std::vector<IsoFile>& files() const { return files_; }
    // Schreibt den Inhalt nach `target`; fehlende Ordner werden angelegt.
    void extract(const IsoFile& file, const std::filesystem::path& target) const;

private:
    std::filesystem::path image_;
    std::uint32_t sectorSize_ = 2048;
    std::uint32_t dataOffset_ = 0;  // Nutzdaten innerhalb eines Sektors
    std::vector<IsoFile> files_;
};

}  // namespace garfield::formats

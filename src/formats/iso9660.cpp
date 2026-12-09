#include "formats/iso9660.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <set>

#include "core/error.h"

namespace garfield::formats {
namespace {

constexpr std::size_t kUserBytes = 2048;
constexpr std::uint32_t kDescriptorSector = 16;
constexpr std::uint32_t kMaxDirectoryBytes = 4U * 1024 * 1024;
constexpr std::size_t kMaxFiles = 100000;
constexpr int kMaxDepth = 8;

struct Sectors {
    std::ifstream stream;
    std::uint32_t sectorSize = 2048;
    std::uint32_t dataOffset = 0;

    bool read(std::uint32_t sector, std::array<char, kUserBytes>& out) {
        stream.clear();
        stream.seekg(static_cast<std::streamoff>(sector) * sectorSize + dataOffset);
        stream.read(out.data(), static_cast<std::streamsize>(out.size()));
        return stream.gcount() == static_cast<std::streamsize>(out.size());
    }
};

std::uint32_t littleEndian(const char* bytes) {
    std::uint32_t value = 0;
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}

bool safeName(const std::string& name) {
    return !name.empty() && name != "." && name != ".." &&
           name.find_first_of("/\\:*?\"<>|") == std::string::npos &&
           std::ranges::all_of(name, [](char c) { return static_cast<unsigned char>(c) >= 32; });
}

void walk(Sectors& sectors, std::uint32_t sector, std::uint32_t size, const std::string& prefix, int depth,
          std::set<std::uint32_t>& visited, std::vector<IsoFile>& files) {
    if (depth > kMaxDepth || size > kMaxDirectoryBytes || !visited.insert(sector).second) {
        throw core::FormatError("ISO: Verzeichnisbaum ist beschädigt");
    }
    std::array<char, kUserBytes> block{};
    for (std::uint32_t part = 0; part * kUserBytes < size; ++part) {
        if (!sectors.read(sector + part, block)) {
            throw core::FormatError("ISO: Verzeichnis liegt außerhalb der Datei");
        }
        std::size_t at = 0;
        // Ein Eintrag überschreitet nie eine Sektorgrenze; Länge 0 beendet den Sektor.
        while (at + 34 <= block.size() && static_cast<unsigned char>(block[at]) >= 34) {
            const auto length = static_cast<unsigned char>(block[at]);
            const auto nameLength = static_cast<unsigned char>(block[at + 32]);
            if (at + length > block.size() || 33U + nameLength > length) {
                throw core::FormatError("ISO: Verzeichniseintrag ist beschädigt");
            }
            const std::uint32_t start = littleEndian(&block[at + 2]);
            const std::uint32_t bytes = littleEndian(&block[at + 10]);
            const bool directory = (block[at + 25] & 0x02) != 0;
            std::string name(&block[at + 33], nameLength);
            at += length;
            if (nameLength == 1 && (name[0] == '\0' || name[0] == '\1')) {
                continue;  // "." und ".."
            }
            name = name.substr(0, name.find(';'));
            if (!name.empty() && name.back() == '.') {
                name.pop_back();
            }
            if (!safeName(name)) {
                throw core::FormatError("ISO: unzulässiger Dateiname");
            }
            if (directory) {
                walk(sectors, start, bytes, prefix + name + "/", depth + 1, visited, files);
            } else {
                files.push_back({prefix + name, start, bytes});
                if (files.size() > kMaxFiles) {
                    throw core::FormatError("ISO: zu viele Dateien");
                }
            }
        }
    }
}

// Das erste FILE einer .cue-Datei, neben ihr gesucht.
std::filesystem::path imageOfCue(const std::filesystem::path& cue) {
    std::ifstream in(cue);
    std::string line;
    while (std::getline(in, line)) {
        const auto first = line.find('"');
        const auto last = line.rfind('"');
        if (line.find("FILE") != std::string::npos && first != std::string::npos && last > first) {
            const std::string name = line.substr(first + 1, last - first - 1);
            return cue.parent_path() / std::filesystem::path(std::u8string(name.begin(), name.end())).filename();
        }
    }
    throw core::FormatError("CUE: keine FILE-Zeile");
}

bool isCue(const std::filesystem::path& file) {
    std::string extension = file.extension().string();
    std::ranges::transform(extension, extension.begin(),
                           [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
    return extension == ".cue";
}

}  // namespace

IsoImage IsoImage::open(const std::filesystem::path& file) {
    IsoImage image;
    image.image_ = isCue(file) ? imageOfCue(file) : file;
    Sectors sectors;
    sectors.stream.open(image.image_, std::ios::binary);
    if (!sectors.stream) {
        throw core::FormatError("ISO: Datei lässt sich nicht öffnen");
    }
    std::array<char, kUserBytes> descriptor{};
    // 2048er-Abbild, Rohabbild Mode 2 Form 1, Rohabbild Mode 1.
    constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 3> kLayouts{{{2048, 0}, {2352, 24}, {2352, 16}}};
    bool found = false;
    for (const auto& [sectorSize, dataOffset] : kLayouts) {
        sectors.sectorSize = sectorSize;
        sectors.dataOffset = dataOffset;
        if (sectors.read(kDescriptorSector, descriptor) && std::memcmp(&descriptor[1], "CD001", 5) == 0 &&
            descriptor[0] == 1) {
            found = true;
            break;
        }
    }
    if (!found) {
        throw core::FormatError("ISO: kein ISO-9660-Dateisystem gefunden");
    }
    image.sectorSize_ = sectors.sectorSize;
    image.dataOffset_ = sectors.dataOffset;
    // Der Eintrag des Wurzelverzeichnisses steht bei Byte 156.
    std::set<std::uint32_t> visited;
    walk(sectors, littleEndian(&descriptor[158]), littleEndian(&descriptor[166]), "", 0, visited, image.files_);
    return image;
}

void IsoImage::extract(const IsoFile& file, const std::filesystem::path& target) const {
    Sectors sectors;
    sectors.sectorSize = sectorSize_;
    sectors.dataOffset = dataOffset_;
    sectors.stream.open(image_, std::ios::binary);
    std::filesystem::create_directories(target.parent_path());
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!sectors.stream || !out) {
        throw core::FormatError("ISO: " + file.path + " lässt sich nicht schreiben");
    }
    std::array<char, kUserBytes> block{};
    std::uint32_t remaining = file.size;
    for (std::uint32_t sector = file.sector; remaining > 0; ++sector) {
        if (!sectors.read(sector, block)) {
            throw core::FormatError("ISO: " + file.path + " ist abgeschnitten");
        }
        const std::uint32_t chunk = std::min<std::uint32_t>(remaining, kUserBytes);
        out.write(block.data(), chunk);
        remaining -= chunk;
    }
    if (!out.flush()) {
        throw core::FormatError("ISO: Schreibfehler bei " + file.path);
    }
}

}  // namespace garfield::formats

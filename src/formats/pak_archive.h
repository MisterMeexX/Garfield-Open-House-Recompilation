#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace garfield::formats {

struct PakEntry {
    std::string name;
    std::size_t offset = 0;
    std::size_t size = 0;
};

// PACK-Archiv (Format siehe ANALYSIS.md 6.1). Hält die Archivdaten selbst.
class PakArchive {
public:
    static PakArchive open(const std::filesystem::path& path);
    static PakArchive fromBytes(std::vector<std::byte> data);

    std::span<const PakEntry> entries() const { return entries_; }

    bool contains(std::string_view name) const { return find(name) != nullptr; }

    // Inhalt der Datei `name` (ohne Beachtung der Groß-/Kleinschreibung).
    // Die Sicht ist so lange gültig wie das Archiv. Wirft FormatError, wenn die Datei fehlt.
    std::span<const std::byte> file(std::string_view name) const;

private:
    const PakEntry* find(std::string_view name) const;

    std::vector<std::byte> data_;
    std::vector<PakEntry> entries_;
};

}  // namespace garfield::formats

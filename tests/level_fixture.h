#pragma once

// Baut ein kleines Test-Level aus selbst erzeugten Daten.

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "fixtures.h"
#include "world/level.h"

namespace fixtures {

// `extra` sind zusätzliche Archivdateien, etwa Modelle; gleichnamige ersetzen die Standarddatei.
inline std::unique_ptr<garfield::world::Level> makeLevel(
    int id, const std::string& ape, const std::vector<std::pair<std::string, Bytes>>& extra = {},
    const garfield::world::CollectTable& collectables = {}, std::optional<garfield::core::Vec3> odieStart = {}) {
    static constexpr std::array<std::string_view, 1> kObjects{"objects.ape"};
    const garfield::world::LevelDescriptor descriptor{id,      "test",  "TEST.PAK", "w.rws",
                                                      "c.bin", "k.bin", kObjects, odieStart};
    std::vector<std::pair<std::string, Bytes>> files{
        {"w.rws", rwWorld()}, {"c.bin", mesh()}, {"k.bin", mesh()}, {"objects.ape", bytesOf(ape)}};
    for (const auto& file : extra) {
        std::erase_if(files, [&file](const auto& standard) { return standard.first == file.first; });
        files.push_back(file);
    }
    const auto archive = garfield::formats::PakArchive::fromBytes(pak(files));
    return garfield::world::Level::load(descriptor, archive, collectables);
}

}  // namespace fixtures

#pragma once

// Die Inventarbilder der Gegenstände (INV_TEX in collect.txt) aus STARTUP.PAK.

#include <cstddef>
#include <filesystem>
#include <memory_resource>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "formats/rw_texture.h"

namespace garfield::platform {

class InventoryIcons {
public:
    // Fehlende oder unlesbare Bilder werden übergangen.
    explicit InventoryIcons(const std::filesystem::path& dataDirectory);

    InventoryIcons(const InventoryIcons&) = delete;
    InventoryIcons& operator=(const InventoryIcons&) = delete;

    std::vector<const formats::RwTexture*> textures() const;
    // Index in textures() zum Gegenstand.
    std::optional<std::size_t> index(std::string_view item) const;

private:
    std::pmr::monotonic_buffer_resource memory_;
    std::vector<std::string> items_;
    std::vector<formats::RwTexture> textures_;
};

}  // namespace garfield::platform

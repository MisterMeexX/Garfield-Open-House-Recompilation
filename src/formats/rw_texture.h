#pragma once

// Textur-Wörterbuch (rwID_PITEXDICTIONARY, 0x23): plattformunabhängige RwImages mit Mipmaps.

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <string>
#include <vector>

namespace garfield::formats {

struct RwMipLevel {
    explicit RwMipLevel(std::pmr::memory_resource* memory) : pixels(memory) {}

    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::pmr::vector<std::uint32_t> pixels;  // RGBA (R im niederwertigsten Byte), zeilenweise von oben
};

enum class RwAddressMode : std::uint8_t { Wrap = 1, Mirror = 2, Clamp = 3, Border = 4 };

struct RwTexture {
    explicit RwTexture(std::pmr::memory_resource* memory) : name(memory), levels(memory) {}

    std::pmr::string name;
    RwAddressMode addressU = RwAddressMode::Wrap;
    RwAddressMode addressV = RwAddressMode::Wrap;
    std::pmr::vector<RwMipLevel> levels;  // mindestens eine, die größte zuerst
};

// Alle Texturen einer .rws-Datei; leer, wenn sie kein Wörterbuch enthält.
std::pmr::vector<RwTexture> parseRwTextures(std::span<const std::byte> file, std::pmr::memory_resource* memory);

}  // namespace garfield::formats

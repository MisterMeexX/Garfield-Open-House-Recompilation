#pragma once

// Bausteine, die Welt- und Modelldateien gemeinsam nutzen.

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <string>
#include <vector>

namespace garfield::formats {

struct RwTexCoord {
    float u = 0.0F;
    float v = 0.0F;
};

struct RwTriangle {
    std::uint16_t material = 0;  // Index in die Materialliste der Welt bzw. Geometrie
    std::array<std::uint16_t, 3> indices{};
};

// Format-Flags von Welten und Geometrien.
inline constexpr std::uint32_t kRwTextured = 0x00000004;
inline constexpr std::uint32_t kRwPrelit = 0x00000008;
inline constexpr std::uint32_t kRwNormals = 0x00000010;
inline constexpr std::uint32_t kRwLit = 0x00000020;  // wird zur Laufzeit beleuchtet
inline constexpr std::uint32_t kRwTextured2 = 0x00000080;
inline constexpr std::uint32_t kRwNative = 0x01000000;  // plattformeigene Daten

std::uint32_t rwTexCoordSets(std::uint32_t format);

// Materialien einer Welt oder Geometrie, beide Listen mit demselben Index.
struct RwMaterialList {
    explicit RwMaterialList(std::pmr::memory_resource* memory) : textureNames(memory), colors(memory) {}

    std::pmr::vector<std::pmr::string> textureNames;  // leer = untexturiert
    std::pmr::vector<std::uint32_t> colors;           // RGBA; Alpha 255 = deckend
};

// Liest den Inhalt eines MaterialList-Chunks.
RwMaterialList readMaterialList(std::span<const std::byte> list, std::pmr::memory_resource* memory);

}  // namespace garfield::formats

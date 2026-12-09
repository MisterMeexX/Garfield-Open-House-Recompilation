#pragma once

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <string>
#include <vector>

#include "core/math.h"
#include "formats/rw_common.h"

namespace garfield::formats {

// Blatt der BSP: ein Stück Geometrie.
struct RwSector {
    explicit RwSector(std::pmr::memory_resource* memory)
        : positions(memory), normals(memory), prelight(memory), texCoords(memory), triangles(memory) {}

    core::Vec3 boxMin;
    core::Vec3 boxMax;
    std::pmr::vector<core::Vec3> positions;
    std::pmr::vector<core::Vec3> normals;     // leer, wenn die Welt keine Normalen hat
    std::pmr::vector<std::uint32_t> prelight;  // RGBA, ggf. leer
    std::pmr::vector<RwTexCoord> texCoords;    // erster UV-Satz, ggf. leer
    std::pmr::vector<RwTriangle> triangles;
};

struct RwBspChild {
    bool isSector = false;
    std::uint32_t index = 0;  // in RwWorld::sectors bzw. RwWorld::nodes
};

enum class RwAxis : std::uint32_t { X = 0, Y = 4, Z = 8 };

// Innerer Knoten. Links liegt alles mit Koordinate <= leftValue, rechts alles >= rightValue;
// die beiden Bereiche dürfen sich überlappen.
struct RwBspNode {
    RwAxis axis = RwAxis::X;
    float split = 0.0F;
    float leftValue = 0.0F;
    float rightValue = 0.0F;
    RwBspChild left;
    RwBspChild right;
};

// Statische Welt einer .rws-Datei. Texturdaten und Kollisions-Plugin werden noch nicht gelesen.
struct RwWorld {
    explicit RwWorld(std::pmr::memory_resource* memory)
        : materials(memory), nodes(memory), sectors(memory) {}

    RwMaterialList materials;
    std::pmr::vector<RwBspNode> nodes;
    std::pmr::vector<RwSector> sectors;
    RwBspChild root;
};

RwWorld parseRwWorld(std::span<const std::byte> file, std::pmr::memory_resource* memory);

}  // namespace garfield::formats

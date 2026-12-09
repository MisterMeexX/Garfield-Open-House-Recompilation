#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

#include "core/math.h"

namespace garfield::formats {

// Dreieck eines .bin-Meshes (Format siehe WORLD_ARCHITECTURE.md 2.2).
struct MeshTriangle {
    std::array<std::uint16_t, 3> indices{};
    std::uint16_t id = 0;
    std::uint32_t attribute = 0;  // vermutlich Oberflächentyp
    core::Vec3 normal;            // nicht normiert
    core::Vec3 center;            // Mitte der Dreiecks-AABB
    core::Vec3 halfExtent;        // halbe Ausdehnung der AABB
    std::uint32_t flags = 0;      // Bedeutung offen
};

// Kollisions- oder Kamera-Mesh. Der Speicher kommt aus der übergebenen Ressource.
struct CollisionMesh {
    explicit CollisionMesh(std::pmr::memory_resource* memory) : vertices(memory), triangles(memory) {}

    std::pmr::vector<core::Vec3> vertices;
    std::pmr::vector<MeshTriangle> triangles;
};

CollisionMesh parseCollisionMesh(std::span<const std::byte> data, std::pmr::memory_resource* memory);

}  // namespace garfield::formats

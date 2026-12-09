#pragma once

// Räumliche Abfragen auf Kollisionsdreiecken in Weltkoordinaten.

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "core/math.h"
#include "world/level.h"

namespace garfield::world {

struct SolidTriangle {
    std::array<core::Vec3, 3> corners;
    core::Vec3 normal;  // Länge 1, zeigt zur begehbaren Seite (Ecken gegen den Uhrzeigersinn)
};

// Flächen mit mindestens diesem Anteil nach oben gelten als Boden.
inline constexpr float kFloorNormalY = 0.6F;

class CollisionWorld {
public:
    // Entartete Dreiecke werden verworfen.
    explicit CollisionWorld(const std::vector<std::array<core::Vec3, 3>>& triangles);

    // Kollisionsmesh eines Levels, mit dessen aktuellem Root-Transform.
    static CollisionWorld fromLevel(const Level& level);

    std::size_t triangleCount() const { return triangles_.size(); }

    // Höhe des höchsten Bodens senkrecht unter `from`, höchstens `maxDrop` tiefer.
    std::optional<float> floorBelow(core::Vec3 from, float maxDrop) const;
    // Höhe der tiefsten Decke senkrecht über `from`, höchstens `maxRise` höher.
    std::optional<float> ceilingAbove(core::Vec3 from, float maxRise) const;

    // Schneidet die Strecke irgendein Dreieck, egal von welcher Seite?
    bool blocks(core::Vec3 from, core::Vec3 to) const;

    // Schiebt eine senkrechte Kapsel (Achse von `bottom` nach `top`) waagerecht aus Wänden heraus.
    // Rückgabe ist die nötige Verschiebung; Böden und Decken bleiben unberücksichtigt.
    core::Vec3 wallPush(core::Vec3 bottom, float top, float radius) const;

private:
    template <typename Visit>
    void forEachNear(float minX, float maxX, float minZ, float maxZ, Visit&& visit) const;
    // Höhe des Dreiecks bei (x, z), falls der Punkt innerhalb seiner Grundfläche liegt.
    static std::optional<float> heightAt(const SolidTriangle& triangle, float x, float z);

    std::vector<SolidTriangle> triangles_;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> cells_;  // Raster in X/Z
};

}  // namespace garfield::world

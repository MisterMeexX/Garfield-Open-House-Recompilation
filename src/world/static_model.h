#pragma once

// Ein einzelnes starres Modell aus einer .rws-Datei samt seinen Texturen, unabhängig von einem Level.
// Das Minispiel (VIDGAME.PAK) stellt solche Modelle selbst auf.

#include <cstddef>
#include <memory>
#include <memory_resource>
#include <span>
#include <vector>

#include "core/math.h"
#include "formats/rw_clump.h"
#include "formats/rw_texture.h"
#include "world/level.h"

namespace garfield::world {

class StaticModel {
public:
    // Wirft core::FormatError, wenn die Datei kein Modell enthält.
    static std::unique_ptr<StaticModel> load(std::span<const std::byte> file);

    StaticModel(const StaticModel&) = delete;
    StaticModel& operator=(const StaticModel&) = delete;

    // Alle Dreiecke in der Lage ``placement``; ``textureIndex`` zählt in texture().
    std::vector<GeometryTriangle> triangles(const core::Frame& placement = {}) const;
    // Achsparallele Hülle im Ursprungssystem des Modells.
    Box bounds() const;

    std::size_t textureCount() const { return textures_.size(); }
    const formats::RwTexture& texture(std::size_t index) const { return textures_.at(index); }

private:
    StaticModel() : clumps_(&arena_), textures_(&arena_) {}

    // Reihenfolge beachten: Die Arena muss alle Container überleben.
    std::pmr::monotonic_buffer_resource arena_;
    std::pmr::vector<formats::RwClump> clumps_;
    std::pmr::vector<formats::RwTexture> textures_;
};

}  // namespace garfield::world
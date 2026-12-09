#pragma once

// Ein geskinntes Modell mit Bewegungen: Garfield (garfield/*.rws) und andere Figuren.

#include <array>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <span>
#include <string_view>
#include <vector>

#include "core/math.h"
#include "formats/pak_archive.h"
#include "formats/rw_animation.h"
#include "formats/rw_clump.h"
#include "formats/rw_texture.h"
#include "world/figure_animator.h"
#include "world/level.h"

namespace garfield::world {

// Datei im Level-Archiv, aus der eine Bewegung stammt.
std::string_view clipFile(Clip clip);

class Character {
public:
    // Garfield mit allen Bewegungen aus Clip; die Figur steht dann mit den Füßen auf Y = 0.
    // Wirft FormatError.
    static std::unique_ptr<Character> load(const formats::PakArchive& archive);
    // Beliebige Figur: Modell und Texturen aus der ersten Datei, je Datei eine Bewegung. Ihr
    // Ursprung bleibt der des Modells.
    static std::unique_ptr<Character> load(const formats::PakArchive& archive,
                                           std::span<const std::string_view> files);

    Character(const Character&) = delete;
    Character& operator=(const Character&) = delete;

    float duration(Clip clip) const { return duration(static_cast<std::size_t>(clip)); }
    float duration(std::size_t animation) const { return animations_.at(animation).duration; }
    std::array<float, kClipCount> durations() const;

    // Die Figur zum Zeitpunkt `time`: Ursprung zwischen den Füßen, Y oben, Blick nach +Z.
    // textureIndex gilt für texture().
    std::vector<GeometryTriangle> pose(Clip clip, float time) const {
        return pose(static_cast<std::size_t>(clip), time);
    }
    std::vector<GeometryTriangle> pose(std::size_t animation, float time) const;

    std::size_t textureCount() const { return textures_.size(); }
    const formats::RwTexture& texture(std::size_t index) const { return textures_.at(index); }

private:
    Character() : textures_(&arena_), clumps_(&arena_) {}

    std::vector<core::Frame> bones(const formats::RwAnimation& animation, float time) const;
    std::vector<GeometryTriangle> skinned(const std::vector<core::Frame>& bones) const;

    // Reihenfolge beachten: Die Arena muss alle Container überleben.
    std::pmr::monotonic_buffer_resource arena_;
    std::pmr::vector<formats::RwTexture> textures_;
    std::pmr::vector<formats::RwClump> clumps_;
    std::vector<formats::RwAnimation> animations_;
    float floor_ = 0.0F;  // tiefster Punkt im Stand, wird auf 0 gelegt
};

}  // namespace garfield::world

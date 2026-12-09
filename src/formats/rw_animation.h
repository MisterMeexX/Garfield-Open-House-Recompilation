#pragma once

// Knochen-Animation (rwID_ANIMANIMATION, 0x1B) im Standard-Keyframe-Schema von RpHAnim.

#include <cstddef>
#include <memory_resource>
#include <span>
#include <vector>

#include "core/math.h"

namespace garfield::formats {

struct RwKeyFrame {
    float time = 0.0F;  // Sekunden
    core::Quat rotation;
    core::Vec3 translation;
};

struct RwAnimation {
    explicit RwAnimation(std::pmr::memory_resource* memory) : tracks(memory) {}

    float duration = 0.0F;
    std::pmr::vector<std::pmr::vector<RwKeyFrame>> tracks;  // je Knochen, nach Zeit sortiert
};

// Die erste Animation der Datei für ein Skelett mit `nodes` Knochen.
// Wirft FormatError, wenn sie fehlt oder nicht passt.
RwAnimation parseRwAnimation(std::span<const std::byte> file, std::size_t nodes, std::pmr::memory_resource* memory);

}  // namespace garfield::formats

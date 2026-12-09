#pragma once

// RenderWare-Spline (RpSpline, Chunk 0x0C): die Stützpunkte einer Bahn, im Spiel die Rennstrecke.

#include <cstddef>
#include <span>
#include <vector>

#include "core/math.h"

namespace garfield::formats {

struct RwSpline {
    bool closed = false;
    std::vector<core::Vec3> points;  // Kontrollpunkte eines kubischen B-Splines
};

// Wirft core::FormatError, wenn die Datei keinen passenden Spline enthält.
RwSpline parseRwSpline(std::span<const std::byte> data);

}  // namespace garfield::formats

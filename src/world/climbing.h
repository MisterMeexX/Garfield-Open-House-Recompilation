#pragma once

// Kletterstangen (AI_CLIMBPOST).

#include <string>
#include <vector>

#include "core/math.h"
#include "world/level.h"

namespace garfield::world {

// Eine senkrechte Stange in Weltkoordinaten.
struct ClimbPost {
    std::string name;
    int level = 0;
    core::Vec3 axis;  // Punkt auf der Achse; Y ist ohne Bedeutung
    float bottom = 0.0F;
    float top = 0.0F;
};

// Alle Stangen eines Levels mit Modell.
std::vector<ClimbPost> findClimbPosts(const Level& level);

}  // namespace garfield::world

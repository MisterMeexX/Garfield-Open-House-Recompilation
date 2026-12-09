#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/math.h"

namespace garfield::render {

// Frei fliegende Kamera im rechtshändigen System des Spiels (Y oben).
// Bei yaw = 0 blickt sie nach +Z, rechts liegt dann -X.
class FlyCamera {
public:
    core::Vec3 position;

    float yawDegrees() const { return yaw_; }
    float pitchDegrees() const { return pitch_; }

    void rotate(float yawDeltaDegrees, float pitchDeltaDegrees) {
        yaw_ = std::fmod(yaw_ + yawDeltaDegrees, 360.0F);
        // Kurz vor der Senkrechten stoppen, sonst ist "oben" nicht mehr eindeutig.
        pitch_ = std::clamp(pitch_ + pitchDeltaDegrees, -89.0F, 89.0F);
    }

    core::Vec3 forward() const {
        const float yaw = radians(yaw_);
        const float pitch = radians(pitch_);
        return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    }

    core::Vec3 right() const {
        const float yaw = radians(yaw_);
        return {-std::cos(yaw), 0.0F, std::sin(yaw)};
    }

    // Bewegung relativ zur Blickrichtung; `up` wirkt entlang der Weltachse Y.
    void move(float ahead, float sideways, float up) {
        position = position + forward() * ahead + right() * sideways + core::Vec3{0.0F, up, 0.0F};
    }

private:
    static float radians(float degrees) { return degrees * std::numbers::pi_v<float> / 180.0F; }

    float yaw_ = 0.0F;
    float pitch_ = 0.0F;
};

}  // namespace garfield::render

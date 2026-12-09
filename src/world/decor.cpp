#include "world/decor.h"

#include <cmath>
#include <functional>

#include "core/text.h"

namespace garfield::world {
namespace {

constexpr float kSwayDegrees = 2.0F;
constexpr float kSwayPeriod = 6.0F;  // Sekunden
constexpr float kTwoPi = 6.2831853F;
constexpr float kLidOpening = 105.0F;  // selbst gewählt

// Deckel einer Truhe: Das Scharnier liegt an der hinteren Oberkante (Ursprung des Deckelmodells) und läuft
// entlang der längeren Seite. Das Vorzeichen des Winkels wird so gewählt, dass sich der Deckel hebt.
void setUpLid(const Level& level, std::size_t instance, DecorCopy& copy) {
    const Box box = level.instanceLocalBounds(instance);
    const core::Vec3 local = box.halfExtent.x >= box.halfExtent.z ? core::Vec3{1.0F, 0.0F, 0.0F} : core::Vec3{0.0F, 0.0F, 1.0F};
    const auto axis = level.instancePoint(instance, local) - copy.pivot;
    const float length = std::sqrt(core::dot(axis, axis));
    copy.axis = length > 0.0F ? axis * (1.0F / length) : core::Vec3{1.0F, 0.0F, 0.0F};
    const auto arm = level.instancePoint(instance, box.center) - copy.pivot;
    // Nach 90 Grad (Rodrigues): arm' = axis x arm + axis (axis . arm).
    const auto turned = core::cross(copy.axis, arm) + copy.axis * core::dot(copy.axis, arm);
    copy.openDegrees = turned.y >= arm.y ? kLidOpening : -kLidOpening;
}

}  // namespace

std::vector<DecorCopy> findDecor(const Level& level) {
    std::vector<DecorCopy> decor;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto placement = level.placement(level.instance(i).object);
        DecorCopy copy;
        // Die Klasse steht je nach Objekt in der Art (AI_ROCKER) oder in CLASSNAME (AI_GENERIC).
        const auto className = placement.source->text("CLASSNAME");
        const auto is = [&](std::string_view name) {
            return core::equalsIgnoreCase(placement.type, name) || (className && core::equalsIgnoreCase(*className, name));
        };
        if (placement.type == "AI_CHEST" && level.instance(i).file.find("chlid") != std::string_view::npos) {
            copy.kind = DecorKind::ChestLid;
        } else if (is("AI_hourhand")) {
            copy.kind = DecorKind::HourHand;
        } else if (is("AI_minutehand")) {
            copy.kind = DecorKind::MinuteHand;
        } else if (is("AI_rocker")) {
            copy.kind = DecorKind::Sway;
        } else if (placement.type == "AI_PICTURE") {
            copy.kind = DecorKind::Picture;
        } else {
            continue;
        }
        copy.name = placement.name;
        copy.level = level.descriptor().id;
        copy.instance = i;
        copy.pivot = level.instancePoint(i, {});
        const auto axis = level.instancePoint(i, {0.0F, 0.0F, 1.0F}) - copy.pivot;
        const float length = std::sqrt(core::dot(axis, axis));
        copy.axis = length > 0.0F ? axis * (1.0F / length) : core::Vec3{0.0F, 0.0F, 1.0F};
        copy.phase = static_cast<float>(std::hash<std::string>{}(copy.name) % 1000) / 1000.0F * kSwayPeriod;
        if (copy.kind == DecorKind::ChestLid) {
            setUpLid(level, i, copy);
        } else if (copy.kind == DecorKind::Picture) {
            copy.openDegrees = placement.pictureRotation.value_or(0.0F);
        }
        decor.push_back(std::move(copy));
    }
    return decor;
}

float decorAngle(const DecorCopy& copy, float seconds, float openness) {
    switch (copy.kind) {
    case DecorKind::HourHand: return std::fmod(seconds / 120.0F, 360.0F);   // 360 Grad in 12 Stunden
    case DecorKind::MinuteHand: return std::fmod(seconds / 10.0F, 360.0F);  // 360 Grad in einer Stunde
    case DecorKind::ChestLid: return copy.openDegrees * openness;
    case DecorKind::Picture: return copy.openDegrees * (1.0F - openness);
    case DecorKind::Sway: return kSwayDegrees * std::sin(kTwoPi * (seconds + copy.phase) / kSwayPeriod);
    }
    return 0.0F;
}

}  // namespace garfield::world
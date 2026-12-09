#include "world/movables.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <optional>

#include "core/text.h"

namespace garfield::world {
namespace {

using core::Vec3;

constexpr float kPushSpeed = 1200.0F;  // selbst gewählt
constexpr float kContact = 60.0F;      // so nah muss die Figur an der Rückseite sein
constexpr float kUseReach = 1200.0F;   // waagerechter Abstand zum Bedienen einer Schublade
constexpr float kUseHeight = 1500.0F;

// AXIS der Schiebe-Objekte. Aus den Daten erschlossen: Nur diese Zuordnung lässt für alle
// vorkommenden Werte (1 bis 3) den Weg DIST im Kollisionsmesh frei.
std::optional<Vec3> pushDirection(float axis) {
    switch (static_cast<int>(axis)) {
    case 1: return Vec3{1.0F, 0.0F, 0.0F};
    case 2: return Vec3{-1.0F, 0.0F, 0.0F};
    case 3: return Vec3{0.0F, 0.0F, 1.0F};
    default: return std::nullopt;
    }
}

Box boundsOf(const std::vector<GeometryTriangle>& triangles) {
    constexpr float huge = std::numeric_limits<float>::max();
    Vec3 low{huge, huge, huge};
    Vec3 high{-huge, -huge, -huge};
    for (const auto& triangle : triangles) {
        for (const auto& v : triangle.vertices) {
            low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
            high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
        }
    }
    if (low.x > high.x) {
        return {};
    }
    return {(low + high) * 0.5F, (high - low) * 0.5F};
}

// Läuft die Figur von hinten gegen den Quader?
bool pushes(const Box& box, Vec3 direction, Vec3 feet, Vec3 velocity, const WalkerSettings& settings) {
    const float speed = std::hypot(velocity.x, velocity.z);
    if (speed <= 0.0F || core::dot(velocity, direction) < speed * 0.7F) {
        return false;
    }
    const Vec3 offset = feet - box.center;
    const float halfAlong = std::abs(direction.x) * box.halfExtent.x + std::abs(direction.z) * box.halfExtent.z;
    const float halfAside = std::abs(direction.z) * box.halfExtent.x + std::abs(direction.x) * box.halfExtent.z;
    const float along = core::dot(offset, direction);
    const float aside = std::abs(offset.x * direction.z - offset.z * direction.x);
    const float top = box.center.y + box.halfExtent.y;
    const float bottom = box.center.y - box.halfExtent.y;
    return along >= -(halfAlong + settings.radius + kContact) && along < -halfAlong * 0.5F &&
           aside <= halfAside + settings.radius * 0.5F && feet.y < top - kContact && feet.y + settings.height > bottom;
}

}  // namespace

std::vector<MovableCopy> findMovables(const Level& level) {
    std::vector<MovableCopy> movables;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto placement = level.placement(level.instance(i).object);
        MovableCopy copy;
        if (placement.type == "AI_PUSH" || placement.type == "AI_CHAIR" || placement.type == "AI_GARDENCHAIR") {
            const auto direction = pushDirection(placement.source->number("AXIS").value_or(0.0F));
            if (!direction) {
                continue;
            }
            copy.kind = MovableKind::Push;
            copy.direction = level.rootTransform().direction(*direction);
            copy.travel = placement.source->number("DIST").value_or(0.0F);
            copy.speed = kPushSpeed;
        } else if (placement.type == "AI_GENERIC" &&
                   (core::equalsIgnoreCase(placement.source->text("CLASSNAME").value_or(""), "AI_step") ||
                    core::equalsIgnoreCase(placement.source->text("CLASSNAME").value_or(""), "AI_SBpush") ||
                    core::equalsIgnoreCase(placement.source->text("CLASSNAME").value_or(""), "AI_FGCHAIR"))) {
            float param = 0.0F;
            if (const auto raw = placement.source->text("PARAMS")) {
                char* next = nullptr;
                param = std::strtof(raw->data(), &next);
                if (param == 0.0F && next != nullptr && *next == ',') {
                    param = std::strtof(next + 1, nullptr);
                }
            } else if (core::equalsIgnoreCase(placement.source->text("CLASSNAME").value_or(""), "AI_step")) {
                param = -3000.0F;
            }
            if (param == 0.0F) {
                continue;
            }
            copy.kind = MovableKind::Push;
            const Vec3 forward = level.instancePoint(i, {0.0F, 0.0F, 1.0F}) - level.instancePoint(i, {});
            const float len = std::hypot(forward.x, forward.z);
            copy.direction = len > 0.0F ? Vec3{forward.x / len, 0.0F, forward.z / len} * (param < 0.0F ? -1.0F : 1.0F)
                                        : Vec3{1.0F, 0.0F, 0.0F};
            copy.travel = std::abs(param);
            copy.speed = kPushSpeed;
        } else if (placement.type == "AI_DRAWER") {
            // Die Schublade kommt nach vorn heraus, in ihrem eigenen System +z.
            copy.kind = MovableKind::Drawer;
            copy.direction = level.instancePoint(i, {0.0F, 0.0F, 1.0F}) - level.instancePoint(i, {});
            copy.travel = placement.source->number("SLIDE").value_or(0.0F);
            copy.speed = placement.source->number("SPEED").value_or(0.0F);
        } else {
            continue;
        }
        copy.name = placement.name;
        copy.level = level.descriptor().id;
        copy.instance = i;
        copy.box = boundsOf(level.instanceTriangles(i));
        movables.push_back(std::move(copy));
    }
    return movables;
}

MovableSet::MovableSet(std::vector<MovableCopy> copies) : copies_(std::move(copies)) {
    for (const auto& copy : copies_) {
        auto found = std::ranges::find(states_, copy.name, &State::name);
        if (found == states_.end()) {
            found = states_.insert(states_.end(), {copy.name});
        }
        stateOf_.push_back(static_cast<std::size_t>(found - states_.begin()));
    }
}

Vec3 MovableSet::offset(std::size_t copy) const {
    return copies_.at(copy).direction * states_[stateOf_[copy]].travelled;
}

std::vector<Box> MovableSet::boxes(int level) const {
    std::vector<Box> boxes;
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        if (copies_[i].level == level) {
            boxes.push_back({copies_[i].box.center + offset(i), copies_[i].box.halfExtent});
        }
    }
    return boxes;
}

void MovableSet::update(float seconds, int level, Vec3 feet, Vec3 velocity, const WalkerSettings& settings) {
    std::vector<bool> moved(states_.size());
    pushing_ = false;
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        const auto& copy = copies_[i];
        auto& state = states_[stateOf_[i]];
        if (moved[stateOf_[i]]) {
            continue;
        }
        if (copy.kind == MovableKind::Drawer) {
            const float step = (state.opening ? copy.speed : -copy.speed) * seconds;
            state.travelled = std::clamp(state.travelled + step, 0.0F, copy.travel);
            moved[stateOf_[i]] = true;
        } else if (copy.level == level) {
            const Box now{copy.box.center + offset(i), copy.box.halfExtent};
            if (pushes(now, copy.direction, feet, velocity, settings)) {
                pushing_ = state.travelled < copy.travel;
                state.travelled = std::min(state.travelled + copy.speed * seconds, copy.travel);
                moved[stateOf_[i]] = true;
            }
        }
    }
}

std::vector<std::pair<std::string, float>> MovableSet::travelled() const {
    std::vector<std::pair<std::string, float>> result;
    for (const auto& state : states_) {
        if (state.travelled > 0.0F) {
            result.emplace_back(state.name, state.travelled);
        }
    }
    return result;
}

void MovableSet::setTravelled(std::string_view name, float distance) {
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        auto& state = states_[stateOf_[i]];
        if (state.name == name) {
            state.travelled = std::clamp(distance, 0.0F, copies_[i].travel);
            state.opening = copies_[i].kind == MovableKind::Drawer && state.travelled > 0.0F;
        }
    }
}

bool MovableSet::use(int level, Vec3 feet, Vec3 facing) {
    std::optional<std::size_t> best;
    float nearest = kUseReach;
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        const auto& copy = copies_[i];
        if (copy.kind != MovableKind::Drawer || copy.level != level) {
            continue;
        }
        const Vec3 towards = copy.box.center + offset(i) - feet;
        const float distance = std::hypot(towards.x, towards.z);
        if (distance <= nearest && std::abs(towards.y) <= kUseHeight &&
            towards.x * facing.x + towards.z * facing.z > 0.0F) {
            nearest = distance;
            best = i;
        }
    }
    if (!best) {
        return false;
    }
    auto& state = states_[stateOf_[*best]];
    state.opening = !state.opening;
    lastUseOpened_ = state.opening;
    return true;
}

}  // namespace garfield::world

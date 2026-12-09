#include "world/walker.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace garfield::world {
namespace {

constexpr float kMaxFallSpeed = 12000.0F;
constexpr int kPushIterations = 4;
constexpr float kBoxLip = 60.0F;  // so viel unter der Oberkante gilt noch als darauf

float top(const Box& box) { return box.center.y + box.halfExtent.y; }

// Steht (x, z) über der Grundfläche, mit etwas Überstand?
bool over(const Box& box, core::Vec3 point, float margin) {
    return std::abs(point.x - box.center.x) <= box.halfExtent.x + margin &&
           std::abs(point.z - box.center.z) <= box.halfExtent.z + margin;
}

// Waagerechte Verschiebung, die die Figur aus den Seiten eines Quaders löst.
core::Vec3 boxPush(const Box& box, core::Vec3 feet, const WalkerSettings& settings) {
    if (feet.y >= top(box) - kBoxLip || feet.y + settings.height <= box.center.y - box.halfExtent.y) {
        return {};
    }
    const float dx = feet.x - box.center.x;
    const float dz = feet.z - box.center.z;
    const float outsideX = dx - std::clamp(dx, -box.halfExtent.x, box.halfExtent.x);
    const float outsideZ = dz - std::clamp(dz, -box.halfExtent.z, box.halfExtent.z);
    const float distance = std::hypot(outsideX, outsideZ);
    if (distance >= settings.radius) {
        return {};
    }
    if (distance > 1.0e-3F) {
        const float scale = (settings.radius - distance) / distance;
        return {outsideX * scale, 0.0F, outsideZ * scale};
    }
    // Mitten drin: durch die nächste Seite hinaus.
    const float exitX = box.halfExtent.x + settings.radius - std::abs(dx);
    const float exitZ = box.halfExtent.z + settings.radius - std::abs(dz);
    return exitX < exitZ ? core::Vec3{std::copysign(exitX, dx), 0.0F, 0.0F}
                         : core::Vec3{0.0F, 0.0F, std::copysign(exitZ, dz)};
}

// Höchster Boden unter `probe`, aus Mesh und Quaderdeckeln.
std::optional<float> floorUnder(const CollisionWorld& world, std::span<const Box> boxes, core::Vec3 feet,
                                core::Vec3 probe, float maxDrop, const WalkerSettings& settings) {
    auto floor = world.floorBelow(probe, maxDrop);
    for (const auto& box : boxes) {
        const float height = top(box);
        if (over(box, feet, settings.radius * 0.5F) && height <= feet.y + kBoxLip && height >= probe.y - maxDrop &&
            (!floor || height > *floor)) {
            floor = height;
        }
    }
    return floor;
}

void step(Walker& walker, const CollisionWorld& world, core::Vec3 velocity, float seconds,
          const WalkerSettings& settings, std::span<const Panel> panels, std::span<const Box> boxes) {
    walker.feet.x += velocity.x * seconds;
    walker.feet.z += velocity.z * seconds;

    // Die Kapsel beginnt über der Stufenhöhe, damit niedrige Kanten nicht als Wand zählen.
    for (int i = 0; i < kPushIterations; ++i) {
        const core::Vec3 bottom{walker.feet.x, walker.feet.y + settings.stepHeight + settings.radius, walker.feet.z};
        const float top = walker.feet.y + settings.height - settings.radius;
        core::Vec3 push = world.wallPush(bottom, top, settings.radius);
        for (const auto& panel : panels) {
            push = push + panelPush(panel, walker.feet + push, settings);
        }
        for (const auto& box : boxes) {
            push = push + boxPush(box, walker.feet + push, settings);
        }
        if (core::dot(push, push) < 0.01F) {
            break;
        }
        walker.feet = walker.feet + push;
    }

    const core::Vec3 probe{walker.feet.x, walker.feet.y + settings.stepHeight, walker.feet.z};
    if (walker.grounded) {
        // Am Boden bleiben, auch treppauf und treppab.
        if (const auto floor = floorUnder(world, boxes, walker.feet, probe, settings.stepHeight * 2.0F, settings)) {
            walker.feet.y = *floor;
            return;
        }
        walker.grounded = false;
    }

    walker.verticalSpeed = std::max(walker.verticalSpeed - settings.gravity * seconds, -kMaxFallSpeed);
    const float change = walker.verticalSpeed * seconds;
    if (change > 0.0F) {
        const core::Vec3 head{walker.feet.x, walker.feet.y + settings.height, walker.feet.z};
        if (const auto ceiling = world.ceilingAbove(head, change)) {
            walker.feet.y = *ceiling - settings.height;
            walker.verticalSpeed = 0.0F;
            return;
        }
        for (const auto& box : boxes) {
            const float underside = box.center.y - box.halfExtent.y;
            if (over(box, walker.feet, 0.0F) && underside >= head.y && underside <= head.y + change) {
                walker.feet.y = underside - settings.height;
                walker.verticalSpeed = 0.0F;
                return;
            }
        }
        walker.feet.y += change;
        return;
    }
    const auto floor = floorUnder(world, boxes, walker.feet, probe, settings.stepHeight - change, settings);
    if (floor && *floor >= walker.feet.y + change) {
        walker.feet.y = *floor;
        walker.verticalSpeed = 0.0F;
        walker.grounded = true;
        return;
    }
    walker.feet.y += change;
}

}  // namespace

core::Vec3 closestOnPanel(const Panel& panel, core::Vec3 point) {
    const float dx = panel.end.x - panel.start.x;
    const float dz = panel.end.z - panel.start.z;
    const float length = dx * dx + dz * dz;
    const float along =
        length > 0.0F ? std::clamp(((point.x - panel.start.x) * dx + (point.z - panel.start.z) * dz) / length,
                                   0.0F, 1.0F)
                      : 0.0F;
    return {panel.start.x + dx * along, point.y, panel.start.z + dz * along};
}

core::Vec3 panelPush(const Panel& panel, core::Vec3 feet, const WalkerSettings& settings) {
    // Wie bei Wänden zählt nur, was über die Stufenhöhe reicht.
    if (feet.y + settings.stepHeight >= panel.top || feet.y + settings.height <= panel.bottom) {
        return {};
    }
    const core::Vec3 away = feet - closestOnPanel(panel, feet);
    const float distance = std::hypot(away.x, away.z);
    const float clearance = settings.radius + panel.halfThickness;
    if (distance >= clearance) {
        return {};
    }
    if (distance > 1.0e-3F) {
        return away * ((clearance - distance) / distance);
    }
    // Mitten in der Fläche: quer zu ihr hinaus.
    const core::Vec3 span = panel.end - panel.start;
    const float length = std::hypot(span.x, span.z);
    return length > 0.0F ? core::Vec3{span.z, 0.0F, -span.x} * (clearance / length) : core::Vec3{};
}

bool panelBlocks(const Panel& panel, core::Vec3 from, core::Vec3 to) {
    const core::Vec3 along = panel.end - panel.start;
    const core::Vec3 reach = to - from;
    const float determinant = along.x * reach.z - along.z * reach.x;
    if (determinant == 0.0F) {
        return false;  // parallel
    }
    const core::Vec3 offset = from - panel.start;
    const float onPanel = (offset.x * reach.z - offset.z * reach.x) / determinant;
    const float onReach = (offset.x * along.z - offset.z * along.x) / determinant;
    const float height = from.y + reach.y * onReach;
    return onPanel >= 0.0F && onPanel <= 1.0F && onReach >= 0.0F && onReach <= 1.0F && height >= panel.bottom &&
           height <= panel.top;
}

void moveWalker(Walker& walker, const CollisionWorld& world, core::Vec3 velocity, bool jump, float seconds,
                const WalkerSettings& settings, std::span<const Panel> panels, std::span<const Box> boxes) {
    if (jump && walker.grounded) {
        walker.grounded = false;
        walker.verticalSpeed = settings.jumpSpeed;
    }
    // Kleine Teilschritte, damit nichts durch Wände tunnelt.
    const float speed = std::max(std::hypot(velocity.x, velocity.z), kMaxFallSpeed);
    const int steps = std::max(1, static_cast<int>(std::ceil(speed * seconds / (settings.radius * 0.4F))));
    for (int i = 0; i < steps; ++i) {
        step(walker, world, velocity, seconds / static_cast<float>(steps), settings, panels, boxes);
    }
}

}  // namespace garfield::world

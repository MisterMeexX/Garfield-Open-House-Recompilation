#include "world/scenery.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/text.h"
#include "world/collision_world.h"

namespace garfield::world {
namespace {

using core::Vec3;
using Triangle = std::array<Vec3, 3>;

constexpr float kLeafDepth = 450.0F;    // so weit steht die feste Tür höchstens vor oder hinter der beweglichen
constexpr float kLeafSlack = 150.0F;    // Abweichung ihrer Ränder
constexpr float kLeafCover = 0.85F;     // Anteil von Breite und Höhe, den ihre Dreiecke überspannen
constexpr float kFlat = 10.0F;
constexpr float kKnobInset = 50.0F;
constexpr float kKnobDepth = 200.0F;
constexpr float kFloorSearch = 300.0F;  // Umkreis und Höhe der Bodensuche bei Sichtblenden
constexpr float kCeilingTop = 100.0F;   // darüber beginnt für das Erdgeschoss der 1. Stock
constexpr float kFloorSlack = 80.0F;    // so dicht unter dem oberen Boden bleibt dessen eigene Geometrie

// Ausdehnung eines Dreiecks in den Achsen einer Tür: entlang, hoch, quer.
struct Span {
    float low = std::numeric_limits<float>::max();
    float high = -std::numeric_limits<float>::max();

    void add(float value) {
        low = std::min(low, value);
        high = std::max(high, value);
    }
    bool within(float from, float to) const { return low >= from && high <= to; }
    float length() const { return high - low; }
};

struct DoorSpace {
    Span along, up, across;
};

DoorSpace inDoorSpace(const Triangle& triangle, const DoorCopy& door, Vec3 axis) {
    DoorSpace result;
    for (const auto& corner : triangle) {
        const Vec3 offset = corner - door.hinge;
        result.along.add(offset.x * axis.x + offset.z * axis.z);
        result.up.add(corner.y);
        result.across.add(offset.z * axis.x - offset.x * axis.z);
    }
    return result;
}

// Sichtblenden sind einfarbig und liegen dort, wo das Level keinen Boden hat.
bool isBackdrop(const GeometryTriangle& triangle, const CollisionWorld& ground) {
    if (!triangle.texture.empty() && !core::equalsIgnoreCase(triangle.texture, "JSblank")) {
        return false;
    }
    const Vec3 middle = (triangle.vertices[0] + triangle.vertices[1] + triangle.vertices[2]) * (1.0F / 3.0F);
    for (const float x : {-kFloorSearch, 0.0F, kFloorSearch}) {
        for (const float z : {-kFloorSearch, 0.0F, kFloorSearch}) {
            if (ground.floorBelow(middle + Vec3{x, kFloorSearch, z}, 1.0e6F)) {
                return false;
            }
        }
    }
    return true;
}

// Das Level des anderen Geschosses, falls das Dreieck vollständig in dessen Höhe liegt, sonst 0.
// Was beide Geschosse berührt (Treppenhaus), bleibt immer stehen.
int copiedStorey(const GeometryTriangle& triangle, const Level& level) {
    const float base = level.rootTransform().translation().y;
    const auto [low, high] =
        std::minmax({triangle.vertices[0].y - base, triangle.vertices[1].y - base, triangle.vertices[2].y - base});
    const int id = level.descriptor().id;
    if (id == kGroundFloorLevel && low > kCeilingTop) {
        return kFirstFloorLevel;
    }
    if (id == kFirstFloorLevel && high < kFirstFloorHeight - kFloorSlack) {
        return kGroundFloorLevel;
    }
    return 0;
}

}  // namespace

std::vector<std::size_t> findStaticDoor(std::span<const Triangle> triangles, const DoorCopy& door) {
    const Vec3 span = door.tip - door.hinge;
    const float width = std::hypot(span.x, span.z);
    const float height = door.top - door.bottom;
    if (width <= 0.0F || height <= 0.0F) {
        return {};
    }
    const Vec3 axis{span.x / width, 0.0F, span.z / width};

    std::vector<std::size_t> found;
    float depth = 0.0F;
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        const auto part = inDoorSpace(triangles[i], door, axis);
        if (part.across.length() <= kFlat && part.across.within(-kLeafDepth, kLeafDepth) &&
            part.along.within(-kLeafSlack, width + kLeafSlack) &&
            part.up.within(door.bottom - kLeafSlack, door.top + kLeafSlack) &&
            part.along.length() >= width * kLeafCover && part.up.length() >= height * kLeafCover) {
            found.push_back(i);
            depth = part.across.low;
        }
    }
    if (found.empty()) {
        return found;
    }
    const std::size_t faces = found.size();
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        const auto part = inDoorSpace(triangles[i], door, axis);
        if (part.across.within(depth - kKnobDepth, depth + kKnobDepth) &&
            part.along.within(kKnobInset, width - kKnobInset) &&
            part.up.within(door.bottom + kKnobInset, door.top - kKnobInset) &&
            std::find(found.begin(), found.begin() + static_cast<std::ptrdiff_t>(faces), i) ==
                found.begin() + static_cast<std::ptrdiff_t>(faces)) {
            found.push_back(i);
        }
    }
    return found;
}

std::vector<int> findStandIns(const Level& level, std::span<const DoorCopy> doors) {
    const auto ground = CollisionWorld::fromLevel(level);
    std::vector<Triangle> triangles;
    std::vector<int> result;
    for (std::size_t sector = 0; sector < level.sectorCount(); ++sector) {
        for (std::size_t i = 0; i < level.sectorTriangleCount(sector); ++i) {
            const auto triangle = level.sectorTriangle(sector, i);
            triangles.push_back(triangle.vertices);
            const bool backdrop = level.descriptor().id != kGardenLevel && isBackdrop(triangle, ground);
            result.push_back(backdrop ? kGardenLevel : copiedStorey(triangle, level));
        }
    }
    for (const auto& door : doors) {
        if (door.level == level.descriptor().id) {
            continue;
        }
        for (const auto index : findStaticDoor(triangles, door)) {
            result[index] = door.level;
        }
    }
    return result;
}

}  // namespace garfield::world

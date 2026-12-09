#include "world/collision_world.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/text.h"

namespace garfield::world {
namespace {

using core::Vec3;

constexpr float kCellSize = 1000.0F;

int cellOf(float coordinate) { return static_cast<int>(std::floor(coordinate / kCellSize)); }

std::uint64_t cellKey(int x, int z) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(z);
}

// Nächster Punkt auf einem Dreieck (nach Ericson, "Real-Time Collision Detection", 5.1.5).
Vec3 closestOnTriangle(Vec3 p, const SolidTriangle& triangle) {
    const auto& [a, b, c] = triangle.corners;
    const Vec3 ab = b - a;
    const Vec3 ac = c - a;
    const Vec3 ap = p - a;
    const float d1 = core::dot(ab, ap);
    const float d2 = core::dot(ac, ap);
    if (d1 <= 0.0F && d2 <= 0.0F) {
        return a;
    }
    const Vec3 bp = p - b;
    const float d3 = core::dot(ab, bp);
    const float d4 = core::dot(ac, bp);
    if (d3 >= 0.0F && d4 <= d3) {
        return b;
    }
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0F && d1 >= 0.0F && d3 <= 0.0F) {
        return a + ab * (d1 / (d1 - d3));
    }
    const Vec3 cp = p - c;
    const float d5 = core::dot(ab, cp);
    const float d6 = core::dot(ac, cp);
    if (d6 >= 0.0F && d5 <= d6) {
        return c;
    }
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0F && d2 >= 0.0F && d6 <= 0.0F) {
        return a + ac * (d2 / (d2 - d6));
    }
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0F && (d4 - d3) >= 0.0F && (d5 - d6) >= 0.0F) {
        return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    }
    const float scale = 1.0F / (va + vb + vc);
    return a + ab * (vb * scale) + ac * (vc * scale);
}

// Nächste Punkte zweier Strecken: p auf [p0,p1], q auf [q0,q1].
std::pair<Vec3, Vec3> closestOnSegments(Vec3 p0, Vec3 p1, Vec3 q0, Vec3 q1) {
    const Vec3 d1 = p1 - p0;
    const Vec3 d2 = q1 - q0;
    const Vec3 r = p0 - q0;
    const float a = core::dot(d1, d1);
    const float e = core::dot(d2, d2);
    const float f = core::dot(d2, r);
    float s = 0.0F;
    float t = 0.0F;
    if (a > 0.0F) {
        const float c = core::dot(d1, r);
        const float b = core::dot(d1, d2);
        const float denominator = a * e - b * b;
        if (denominator > 0.0F) {
            s = std::clamp((b * f - c * e) / denominator, 0.0F, 1.0F);
        }
        t = e > 0.0F ? (b * s + f) / e : 0.0F;
        if (t < 0.0F) {
            t = 0.0F;
            s = std::clamp(-c / a, 0.0F, 1.0F);
        } else if (t > 1.0F) {
            t = 1.0F;
            s = std::clamp((b - c) / a, 0.0F, 1.0F);
        }
    } else if (e > 0.0F) {
        t = std::clamp(f / e, 0.0F, 1.0F);
    }
    return {p0 + d1 * s, q0 + d2 * t};
}

// Kürzester Abstand zwischen der Achse [bottom, top] und dem Dreieck: (Punkt auf Achse, auf Dreieck).
std::pair<Vec3, Vec3> closestAxisTriangle(Vec3 bottom, Vec3 top, const SolidTriangle& triangle) {
    // Durchstößt die Achse das Dreieck, ist der Abstand null.
    const float low = core::dot(bottom - triangle.corners[0], triangle.normal);
    const float high = core::dot(top - triangle.corners[0], triangle.normal);
    if (low * high < 0.0F) {
        const Vec3 hit = bottom + (top - bottom) * (low / (low - high));
        const Vec3 onTriangle = closestOnTriangle(hit, triangle);
        if (core::dot(hit - onTriangle, hit - onTriangle) < 1.0F) {
            return {hit, onTriangle};
        }
    }

    std::pair<Vec3, Vec3> best{bottom, closestOnTriangle(bottom, triangle)};
    const auto consider = [&best](Vec3 onAxis, Vec3 onTriangle) {
        const Vec3 now = onAxis - onTriangle;
        const Vec3 before = best.first - best.second;
        if (core::dot(now, now) < core::dot(before, before)) {
            best = {onAxis, onTriangle};
        }
    };
    consider(top, closestOnTriangle(top, triangle));
    for (std::size_t i = 0; i < 3; ++i) {
        const auto [onAxis, onEdge] =
            closestOnSegments(bottom, top, triangle.corners[i], triangle.corners[(i + 1) % 3]);
        consider(onAxis, onEdge);
    }
    return best;
}

// Möller-Trumbore, beschränkt auf die Strecke von `from` nach `to`.
bool crosses(Vec3 from, Vec3 to, const SolidTriangle& triangle) {
    const auto cross = [](Vec3 u, Vec3 v) {
        return Vec3{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
    };
    const auto& [a, b, c] = triangle.corners;
    const Vec3 direction = to - from;
    const Vec3 ab = b - a;
    const Vec3 ac = c - a;
    const Vec3 p = cross(direction, ac);
    const float determinant = core::dot(ab, p);
    if (std::abs(determinant) < 1.0e-6F) {
        return false;  // parallel
    }
    const Vec3 offset = from - a;
    const float u = core::dot(offset, p) / determinant;
    const Vec3 q = cross(offset, ab);
    const float v = core::dot(direction, q) / determinant;
    const float t = core::dot(ac, q) / determinant;
    return u >= 0.0F && v >= 0.0F && u + v <= 1.0F && t >= 0.0F && t <= 1.0F;
}

void appendBoxTriangles(Vec3 bMin, Vec3 bMax, std::vector<std::array<Vec3, 3>>& out) {
    const Vec3 c000{bMin.x, bMin.y, bMin.z};
    const Vec3 c001{bMin.x, bMin.y, bMax.z};
    const Vec3 c010{bMin.x, bMax.y, bMin.z};
    const Vec3 c011{bMin.x, bMax.y, bMax.z};
    const Vec3 c100{bMax.x, bMin.y, bMin.z};
    const Vec3 c101{bMax.x, bMin.y, bMax.z};
    const Vec3 c110{bMax.x, bMax.y, bMin.z};
    const Vec3 c111{bMax.x, bMax.y, bMax.z};
    // 12 Dreiecke mit nach außen zeigenden Normalen.
    out.push_back({c000, c101, c001});
    out.push_back({c000, c100, c101});  // -Y
    out.push_back({c010, c011, c111});
    out.push_back({c010, c111, c110});  // +Y
    out.push_back({c000, c001, c011});
    out.push_back({c000, c011, c010});  // -X
    out.push_back({c100, c111, c101});
    out.push_back({c100, c110, c111});  // +X
    out.push_back({c000, c110, c100});
    out.push_back({c000, c010, c110});  // -Z
    out.push_back({c001, c101, c111});
    out.push_back({c001, c111, c011});  // +Z
}

bool isSolidProp(const Placement& placement, std::string_view file) {
    if (placement.source && placement.source->text("COL") == "1") {
        return true;
    }
    if (placement.type == "AI_CHEST" && file.find("chbase") != std::string_view::npos) {
        return true;
    }
    if (placement.type == "AI_DOOR" && placement.source && placement.source->text("FREE") != "TRUE") {
        return true;
    }
    const auto cls = placement.source ? placement.source->text("CLASSNAME").value_or("") : std::string_view{};
    if (core::equalsIgnoreCase(cls, "AI_FGCHAIR")) {
        if (const auto raw = placement.source ? placement.source->text("PARAMS") : std::nullopt) {
            char* next = nullptr;
            const float p0 = std::strtof(raw->data(), &next);
            const float p1 = (next != nullptr && *next == ',') ? std::strtof(next + 1, nullptr) : 0.0F;
            if (p0 != 0.0F || p1 != 0.0F) {
                return false;
            }
        }
        return true;
    }
    return core::equalsIgnoreCase(cls, "AI_FIREPLACE") || core::equalsIgnoreCase(cls, "AI_TYRE") ||
           core::equalsIgnoreCase(cls, "AI_PUMPKIN") || core::equalsIgnoreCase(cls, "AI_MOWER") ||
           core::equalsIgnoreCase(cls, "AI_BUSH") || core::equalsIgnoreCase(cls, "AI_FENCE") ||
           core::equalsIgnoreCase(cls, "AI_TREE") || core::equalsIgnoreCase(cls, "AI_BIRDBATH") ||
           core::equalsIgnoreCase(cls, "AI_DENCHRBOUNCE") || core::equalsIgnoreCase(cls, "AI_PONDPLANT") ||
           core::equalsIgnoreCase(cls, "AI_BENCH") || core::equalsIgnoreCase(cls, "AI_FGTABLE") ||
           core::equalsIgnoreCase(cls, "AI_KENNEL") || core::equalsIgnoreCase(cls, "AI_CAR") ||
           core::equalsIgnoreCase(cls, "AI_CARBON") || core::equalsIgnoreCase(cls, "AI_CARBOOT") ||
           core::equalsIgnoreCase(cls, "AI_CARDOOR") || core::equalsIgnoreCase(cls, "AI_POT") ||
           core::equalsIgnoreCase(cls, "AI_GATE") || core::equalsIgnoreCase(cls, "AI_MAILBOX") ||
           core::equalsIgnoreCase(cls, "AI_GAMECHAIR") || core::equalsIgnoreCase(cls, "AI_GAMESOFA") ||
           core::equalsIgnoreCase(cls, "AI_GAMEJUKEBOX") || core::equalsIgnoreCase(cls, "AI_GAMESTV") ||
           core::equalsIgnoreCase(cls, "AI_FISHTANK") || core::equalsIgnoreCase(cls, "AI_CATBED") ||
           core::equalsIgnoreCase(cls, "AI_BIN") || core::equalsIgnoreCase(cls, "AI_CLOCK") ||
           core::equalsIgnoreCase(cls, "AI_ATTICHAT") || core::equalsIgnoreCase(cls, "AI_TELESCOPE") ||
           core::equalsIgnoreCase(cls, "AI_SMALLBEDMATRESS") || core::equalsIgnoreCase(cls, "AI_CLIMBPOST");
}

}  // namespace

CollisionWorld::CollisionWorld(const std::vector<std::array<Vec3, 3>>& triangles) {
    triangles_.reserve(triangles.size());
    for (const auto& corners : triangles) {
        const Vec3 u = corners[1] - corners[0];
        const Vec3 v = corners[2] - corners[0];
        const Vec3 cross{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        const float length = std::sqrt(core::dot(cross, cross));
        if (length <= 0.0F) {
            continue;
        }
        const auto index = static_cast<std::uint32_t>(triangles_.size());
        triangles_.push_back({corners, cross * (1.0F / length)});

        const auto [minX, maxX] = std::minmax({corners[0].x, corners[1].x, corners[2].x});
        const auto [minZ, maxZ] = std::minmax({corners[0].z, corners[1].z, corners[2].z});
        for (int x = cellOf(minX); x <= cellOf(maxX); ++x) {
            for (int z = cellOf(minZ); z <= cellOf(maxZ); ++z) {
                cells_[cellKey(x, z)].push_back(index);
            }
        }
    }
}

CollisionWorld CollisionWorld::fromLevel(const Level& level) {
    std::vector<std::array<Vec3, 3>> triangles;
    triangles.reserve(level.triangleCount(MeshKind::Collision));
    for (std::size_t i = 0; i < level.triangleCount(MeshKind::Collision); ++i) {
        triangles.push_back(level.triangle(MeshKind::Collision, i).vertices);
    }
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto inst = level.instance(i);
        const auto placement = level.placement(inst.object);
        if (!isSolidProp(placement, inst.file)) {
            continue;
        }
        const auto mesh = level.instanceTriangles(i);
        if (mesh.empty()) {
            continue;
        }
        const auto cls = placement.source ? placement.source->text("CLASSNAME").value_or("") : std::string_view{};
        if (core::equalsIgnoreCase(cls, "AI_FENCE") || core::equalsIgnoreCase(cls, "AI_GATE")) {
            // Zaun-Dreiecke direkt + hohe unsichtbare Sprung-Blocker (+3000 Y) darüber.
            for (const auto& tri : mesh) {
                triangles.push_back(tri.vertices);
                const Vec3 lift{0.0F, 3000.0F, 0.0F};
                triangles.push_back({tri.vertices[0], tri.vertices[1], tri.vertices[1] + lift});
                triangles.push_back({tri.vertices[0], tri.vertices[1] + lift, tri.vertices[0] + lift});
            }
            continue;
        }
        Vec3 bMin{1.0e9F, 1.0e9F, 1.0e9F};
        Vec3 bMax{-1.0e9F, -1.0e9F, -1.0e9F};
        for (const auto& tri : mesh) {
            for (const auto& v : tri.vertices) {
                bMin = {std::min(bMin.x, v.x), std::min(bMin.y, v.y), std::min(bMin.z, v.z)};
                bMax = {std::max(bMax.x, v.x), std::max(bMax.y, v.y), std::max(bMax.z, v.z)};
            }
        }
        appendBoxTriangles(bMin, bMax, triangles);
    }
    return CollisionWorld(triangles);
}

// Dreiecke, die mehrere Zellen berühren, können mehrfach besucht werden.
template <typename Visit>
void CollisionWorld::forEachNear(float minX, float maxX, float minZ, float maxZ, Visit&& visit) const {
    for (int x = cellOf(minX); x <= cellOf(maxX); ++x) {
        for (int z = cellOf(minZ); z <= cellOf(maxZ); ++z) {
            const auto cell = cells_.find(cellKey(x, z));
            if (cell == cells_.end()) {
                continue;
            }
            for (const auto index : cell->second) {
                visit(triangles_[index]);
            }
        }
    }
}

std::optional<float> CollisionWorld::heightAt(const SolidTriangle& triangle, float x, float z) {
    const auto& [a, b, c] = triangle.corners;
    const float area = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
    if (area == 0.0F) {
        return std::nullopt;
    }
    const float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / area;
    const float v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / area;
    constexpr float slack = 1.0e-4F;  // damit Nähte zwischen Dreiecken keine Löcher sind
    if (u < -slack || v < -slack || u + v > 1.0F + slack) {
        return std::nullopt;
    }
    return u * a.y + v * b.y + (1.0F - u - v) * c.y;
}

std::optional<float> CollisionWorld::floorBelow(Vec3 from, float maxDrop) const {
    std::optional<float> best;
    forEachNear(from.x, from.x, from.z, from.z, [&](const SolidTriangle& triangle) {
        if (triangle.normal.y < kFloorNormalY) {
            return;
        }
        const auto height = heightAt(triangle, from.x, from.z);
        if (height && *height <= from.y && *height >= from.y - maxDrop && (!best || *height > *best)) {
            best = height;
        }
    });
    return best;
}

std::optional<float> CollisionWorld::ceilingAbove(Vec3 from, float maxRise) const {
    std::optional<float> best;
    forEachNear(from.x, from.x, from.z, from.z, [&](const SolidTriangle& triangle) {
        if (triangle.normal.y > -kFloorNormalY) {
            return;
        }
        const auto height = heightAt(triangle, from.x, from.z);
        if (height && *height >= from.y && *height <= from.y + maxRise && (!best || *height < *best)) {
            best = height;
        }
    });
    return best;
}

bool CollisionWorld::blocks(Vec3 from, Vec3 to) const {
    const auto [minX, maxX] = std::minmax(from.x, to.x);
    const auto [minZ, maxZ] = std::minmax(from.z, to.z);
    bool hit = false;
    forEachNear(minX, maxX, minZ, maxZ,
                [&](const SolidTriangle& triangle) { hit = hit || crosses(from, to, triangle); });
    return hit;
}

Vec3 CollisionWorld::wallPush(Vec3 bottom, float top, float radius) const {
    Vec3 total{};
    forEachNear(bottom.x - radius, bottom.x + radius, bottom.z - radius, bottom.z + radius,
                [&](const SolidTriangle& triangle) {
                    if (std::abs(triangle.normal.y) >= kFloorNormalY) {
                        return;  // Boden oder Decke
                    }
                    const Vec3 low = bottom + total;
                    const Vec3 high{low.x, std::max(top, low.y), low.z};
                    const auto [onAxis, onTriangle] = closestAxisTriangle(low, high, triangle);
                    // Rückseiten halten nicht auf.
                    if (core::dot(onAxis - triangle.corners[0], triangle.normal) < -radius * 0.5F) {
                        return;
                    }
                    const Vec3 away = onAxis - onTriangle;
                    const float distance = std::sqrt(core::dot(away, away));
                    if (distance >= radius) {
                        return;
                    }
                    Vec3 direction{away.x, 0.0F, away.z};
                    // Steckt die Achse in der Fläche oder liegt sie dahinter, entscheidet die Normale.
                    if (core::dot(away, triangle.normal) <= 0.0F) {
                        direction = {triangle.normal.x, 0.0F, triangle.normal.z};
                    }
                    const float length = std::sqrt(core::dot(direction, direction));
                    if (length > 1.0e-3F) {
                        total = total + direction * ((radius - distance) / length);
                    }
                });
    return total;
}

void appendBoxTriangles(Vec3 bMin, Vec3 bMax, std::vector<std::array<Vec3, 3>>& out) {
    const Vec3 c000{bMin.x, bMin.y, bMin.z};
    const Vec3 c001{bMin.x, bMin.y, bMax.z};
    const Vec3 c010{bMin.x, bMax.y, bMin.z};
    const Vec3 c011{bMin.x, bMax.y, bMax.z};
    const Vec3 c100{bMax.x, bMin.y, bMin.z};
    const Vec3 c101{bMax.x, bMin.y, bMax.z};
    const Vec3 c110{bMax.x, bMax.y, bMin.z};
    const Vec3 c111{bMax.x, bMax.y, bMax.z};
    // 12 Dreiecke mit nach außen zeigenden Normalen.
    out.push_back({c000, c101, c001});
    out.push_back({c000, c100, c101});  // -Y
    out.push_back({c010, c011, c111});
    out.push_back({c010, c111, c110});  // +Y
    out.push_back({c000, c001, c011});
    out.push_back({c000, c011, c010});  // -X
    out.push_back({c100, c111, c101});
    out.push_back({c100, c110, c111});  // +X
    out.push_back({c000, c110, c100});
    out.push_back({c000, c010, c110});  // -Z
    out.push_back({c001, c101, c111});
    out.push_back({c001, c111, c011});  // +Z
}

bool isSolidProp(const Placement& placement, std::string_view file) {
    if (placement.source && placement.source->text("COL") == "1") {
        return true;
    }
    if (placement.type == "AI_CHEST" && file.find("chbase") != std::string_view::npos) {
        return true;
    }
    if (placement.type == "AI_DOOR" && placement.source && placement.source->text("FREE") != "TRUE") {
        return true;
    }
    const auto cls = placement.source ? placement.source->text("CLASSNAME").value_or("") : std::string_view{};
    if (core::equalsIgnoreCase(cls, "AI_FGCHAIR")) {
        if (const auto raw = placement.source ? placement.source->text("PARAMS") : std::nullopt) {
            char* next = nullptr;
            const float p0 = std::strtof(raw->data(), &next);
            const float p1 = (next != nullptr && *next == ',') ? std::strtof(next + 1, nullptr) : 0.0F;
            if (p0 != 0.0F || p1 != 0.0F) {
                return false;
            }
        }
        return true;
    }
    return core::equalsIgnoreCase(cls, "AI_FIREPLACE") || core::equalsIgnoreCase(cls, "AI_TYRE") ||
           core::equalsIgnoreCase(cls, "AI_PUMPKIN") || core::equalsIgnoreCase(cls, "AI_MOWER") ||
           core::equalsIgnoreCase(cls, "AI_BUSH") || core::equalsIgnoreCase(cls, "AI_FENCE") ||
           core::equalsIgnoreCase(cls, "AI_TREE") || core::equalsIgnoreCase(cls, "AI_BIRDBATH") ||
           core::equalsIgnoreCase(cls, "AI_DENCHRBOUNCE") || core::equalsIgnoreCase(cls, "AI_PONDPLANT") ||
           core::equalsIgnoreCase(cls, "AI_BENCH") || core::equalsIgnoreCase(cls, "AI_FGTABLE") ||
           core::equalsIgnoreCase(cls, "AI_KENNEL") || core::equalsIgnoreCase(cls, "AI_CAR") ||
           core::equalsIgnoreCase(cls, "AI_CARBON") || core::equalsIgnoreCase(cls, "AI_CARBOOT") ||
           core::equalsIgnoreCase(cls, "AI_CARDOOR") || core::equalsIgnoreCase(cls, "AI_POT") ||
           core::equalsIgnoreCase(cls, "AI_GATE") || core::equalsIgnoreCase(cls, "AI_MAILBOX") ||
           core::equalsIgnoreCase(cls, "AI_GAMECHAIR") || core::equalsIgnoreCase(cls, "AI_GAMESOFA") ||
           core::equalsIgnoreCase(cls, "AI_GAMEJUKEBOX") || core::equalsIgnoreCase(cls, "AI_GAMESTV") ||
           core::equalsIgnoreCase(cls, "AI_FISHTANK") || core::equalsIgnoreCase(cls, "AI_CATBED") ||
           core::equalsIgnoreCase(cls, "AI_BIN") || core::equalsIgnoreCase(cls, "AI_CLOCK") ||
           core::equalsIgnoreCase(cls, "AI_ATTICHAT") || core::equalsIgnoreCase(cls, "AI_TELESCOPE") ||
           core::equalsIgnoreCase(cls, "AI_SMALLBEDMATRESS") || core::equalsIgnoreCase(cls, "AI_CLIMBPOST");
}

}  // namespace garfield::world

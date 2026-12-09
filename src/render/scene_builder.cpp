#include "render/scene_builder.h"

#include "world/errands.h"
#include "world/movables.h"
#include "world/pickups.h"
#include "world/scenery.h"

#include <algorithm>
#include <limits>
#include <map>
#include <string_view>

namespace garfield::render {
namespace {

constexpr std::uint32_t kCollisionColor = 0xFF40FF40;  // grün
constexpr std::uint32_t kCameraColor = 0xFFFFC040;     // hellblau
constexpr std::uint32_t kPortalColor = 0xFFFF30FF;     // magenta
constexpr std::uint32_t kDoorColor = 0xFF00E0FF;       // gelb
constexpr std::uint32_t kObjectColor = 0xFFFFFFFF;
constexpr float kMarkerHalfSize = 90.0F;

void addMeshLines(const world::Level& level, world::MeshKind kind, std::uint32_t color,
                  std::vector<Vertex>& out) {
    out.reserve(level.triangleCount(kind) * 6);
    for (std::size_t i = 0; i < level.triangleCount(kind); ++i) {
        const auto triangle = level.triangle(kind, i);
        for (std::size_t corner = 0; corner < 3; ++corner) {
            out.push_back({triangle.vertices[corner], color});
            out.push_back({triangle.vertices[(corner + 1) % 3], color});
        }
    }
}

// Die zwölf Kanten einer achsparallelen Box.
void addBox(core::Vec3 center, core::Vec3 half, std::uint32_t color, std::vector<Vertex>& out) {
    const auto corner = [&](int index) {
        return Vertex{{center.x + ((index & 1) ? half.x : -half.x),
                       center.y + ((index & 2) ? half.y : -half.y),
                       center.z + ((index & 4) ? half.z : -half.z)},
                      color};
    };
    for (int from = 0; from < 8; ++from) {
        for (const int bit : {1, 2, 4}) {
            if ((from & bit) == 0) {
                out.push_back(corner(from));
                out.push_back(corner(from | bit));
            }
        }
    }
}

std::uint32_t modulate(std::uint32_t light, std::uint32_t material) {
    std::uint32_t result = material & 0xFF000000;  // Deckkraft kommt allein aus dem Material
    for (int shift = 0; shift < 24; shift += 8) {
        const std::uint32_t product = ((light >> shift) & 0xFF) * ((material >> shift) & 0xFF);
        result |= ((product + 127) / 255) << shift;
    }
    return result;
}

// Sammelt Dreiecke nach Textur und legt sie am Ende als Abschnitte hintereinander.
class BatchBuilder {
public:
    void add(const world::GeometryTriangle& triangle) {
        auto& out = groups_[triangle.textureIndex];
        for (std::size_t corner = 0; corner < 3; ++corner) {
            out.push_back({triangle.vertices[corner], modulate(triangle.prelight[corner], triangle.materialColor),
                           triangle.texCoords[corner].u, triangle.texCoords[corner].v});
        }
    }

    TriangleList build() const {
        TriangleList list;
        for (const auto& [texture, vertices] : groups_) {
            list.batches.push_back({texture, list.vertices.size(), vertices.size()});
            list.vertices.insert(list.vertices.end(), vertices.begin(), vertices.end());
        }
        return list;
    }

private:
    std::map<std::size_t, std::vector<Vertex>> groups_;
};

// Verteilt Dreiecke auf den deckenden und den durchscheinenden Durchgang.
class Sorter {
public:
    explicit Sorter(const std::vector<bool>& softTextures) : softTextures_(softTextures) {}

    void add(const world::GeometryTriangle& triangle) {
        const bool soft = triangle.textureIndex != world::kNoTexture && softTextures_[triangle.textureIndex];
        const bool translucent = soft || (triangle.materialColor >> 24) != 0xFF;
        (translucent ? translucent_ : opaque_).add(triangle);
    }

    TriangleList opaque() const { return opaque_.build(); }
    TriangleList translucent() const { return translucent_.build(); }

private:
    const std::vector<bool>& softTextures_;
    BatchBuilder opaque_;
    BatchBuilder translucent_;
};

// Würfel für Portale und für alle Objekte, die nicht schon als Modell zu sehen sind.
void addMarkers(const world::Level& level, std::vector<Vertex>& out) {
    std::vector<bool> modelled(level.objectCount());
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        modelled[level.instance(i).object] = true;
    }
    for (std::size_t i = 0; i < level.objectCount(); ++i) {
        const auto placement = level.placement(i);
        if (!placement.position || placement.type == "CHECKPOINT" || modelled[i]) {
            continue;
        }
        const core::Vec3 small{kMarkerHalfSize, kMarkerHalfSize, kMarkerHalfSize};
        if (placement.type == "AI_PORTAL") {
            addBox(*placement.position, small * 2.0F, kPortalColor, out);
            // Ob SIZE die volle oder halbe Ausdehnung meint, ist offen; hier als volle gezeichnet.
            if (placement.size && placement.size->x > 0.0F) {
                addBox(*placement.position, *placement.size * 0.5F, kPortalColor, out);
            }
        } else if (placement.type.find("DOOR") != std::string_view::npos) {
            addBox(*placement.position, small * 2.0F, kDoorColor, out);
        } else {
            addBox(*placement.position, small, kObjectColor, out);
        }
    }
}

Bounds meshBounds(const world::Level& level) {
    constexpr float huge = std::numeric_limits<float>::max();
    Bounds bounds{{huge, huge, huge}, {-huge, -huge, -huge}};
    for (std::size_t i = 0; i < level.vertexCount(world::MeshKind::Collision); ++i) {
        const auto v = level.vertex(world::MeshKind::Collision, i);
        bounds.min = {std::min(bounds.min.x, v.x), std::min(bounds.min.y, v.y), std::min(bounds.min.z, v.z)};
        bounds.max = {std::max(bounds.max.x, v.x), std::max(bounds.max.y, v.y), std::max(bounds.max.z, v.z)};
    }
    return bounds;
}

}  // namespace

bool hasSoftAlpha(const formats::RwTexture& texture) {
    const auto& pixels = texture.levels.at(0).pixels;
    const auto partial = std::ranges::count_if(pixels, [](std::uint32_t color) {
        const std::uint32_t alpha = color >> 24;
        return alpha >= 16 && alpha < 240;
    });
    return static_cast<std::size_t>(partial) * 100 > pixels.size() * 15;  // mehr als 15 %
}

void append(TriangleList& list, const TriangleList& more) {
    const std::size_t offset = list.vertices.size();
    list.vertices.insert(list.vertices.end(), more.vertices.begin(), more.vertices.end());
    for (Batch batch : more.batches) {
        batch.first += offset;
        list.batches.push_back(batch);
    }
}

TriangleList buildFigure(std::span<const world::GeometryTriangle> triangles, const core::Transform& placement) {
    BatchBuilder batches;
    for (world::GeometryTriangle triangle : triangles) {
        for (auto& vertex : triangle.vertices) {
            vertex = placement.point(vertex);
        }
        batches.add(triangle);
    }
    return batches.build();
}

LevelGeometry buildLevelGeometry(const world::Level& level, std::span<const world::DoorCopy> allDoors) {
    LevelGeometry geometry;
    geometry.level = level.descriptor().id;
    std::vector<bool> soft(level.textureCount());
    for (std::size_t i = 0; i < level.textureCount(); ++i) {
        geometry.textures.push_back(&level.texture(i));
        soft[i] = hasSoftAlpha(level.texture(i));
    }

    const int levelId = level.descriptor().id;
    const bool addCeilings = levelId == 2 || levelId == world::kGroundFloorLevel || levelId == world::kFirstFloorLevel ||
                             levelId == 5 || levelId == 12 || levelId == 13 || levelId == 14;
    const auto standIns = world::findStandIns(level, allDoors);
    Sorter solid(soft);
    std::map<int, Sorter> conditional;  // nach dem Level, das die Flächen ersetzt
    std::size_t index = 0;
    for (std::size_t sector = 0; sector < level.sectorCount(); ++sector) {
        for (std::size_t i = 0; i < level.sectorTriangleCount(sector); ++i, ++index) {
            const int hiddenBy = standIns[index];
            Sorter& target = hiddenBy == 0 ? solid : conditional.try_emplace(hiddenBy, soft).first->second;
            const auto tri = level.sectorTriangle(sector, i);
            target.add(tri);
            if (addCeilings && hiddenBy == 0 &&
                (tri.textureIndex == world::kNoTexture || !soft[tri.textureIndex])) {
                const core::Vec3 a = tri.vertices[1] - tri.vertices[0];
                const core::Vec3 b = tri.vertices[2] - tri.vertices[0];
                const core::Vec3 n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
                const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
                if (len > 1.0e-3F && n.y > 0.7F * len) {
                    auto underside = tri;
                    for (auto& v : underside.vertices) {
                        v.y -= 2.0F;
                    }
                    std::swap(underside.vertices[1], underside.vertices[2]);
                    std::swap(underside.prelight[1], underside.prelight[2]);
                    std::swap(underside.texCoords[1], underside.texCoords[2]);
                    for (auto& light : underside.prelight) {
                        light = modulate(light, 0xFFB3B3B3U);
                    }
                    solid.add(underside);
                }
            }
        }
    }
    geometry.world = solid.opaque();
    geometry.worldTranslucent = solid.translucent();
    for (const auto& [hiddenBy, sorter] : conditional) {
        geometry.standIns.push_back({hiddenBy, sorter.opaque(), sorter.translucent()});
    }

    // Türen, Sammelgegenstände, deren Plätze und Bewegliches bekommen eigene Listen, weil sich ihr Zustand ändert.
    std::vector<bool> separate(level.instanceCount());
    const auto ownList = [&](std::size_t instance) {
        separate[instance] = true;
        Sorter sorter(soft);
        for (const auto& triangle : level.instanceTriangles(instance)) {
            sorter.add(triangle);
        }
        return sorter;
    };
    for (const auto& door : world::findDoors(level)) {
        const auto sorter = ownList(door.instance);
        geometry.doors.push_back({door.hinge, sorter.opaque(), sorter.translucent()});
    }
    for (const auto& item : world::findPickups(level)) {
        const auto sorter = ownList(item.instance);
        geometry.pickups.push_back({sorter.opaque(), sorter.translucent()});
    }
    for (const auto& spot : world::findReturnSpots(level)) {
        auto sorter = ownList(spot.instance);
        auto translucent = sorter.translucent();
        if (translucent.batches.empty()) {
            Sorter ghost(soft);
            for (auto triangle : level.instanceTriangles(spot.instance)) {
                triangle.materialColor = (triangle.materialColor & 0x00FFFFFFU) | 0x55000000U;
                ghost.add(triangle);
            }
            translucent = ghost.translucent();
        }
        geometry.returns.push_back({sorter.opaque(), std::move(translucent)});
    }
    for (const auto& movable : world::findMovables(level)) {
        const auto sorter = ownList(movable.instance);
        geometry.movables.push_back({sorter.opaque(), sorter.translucent()});
    }

    for (const auto& ball : world::findBalls(level)) {
        const auto sorter = ownList(ball.instance);
        geometry.balls.push_back({sorter.opaque(), sorter.translucent()});
    }
    for (const auto& piece : world::findDecor(level)) {
        const auto sorter = ownList(piece.instance);
        geometry.decor.push_back({piece.pivot, piece.axis, sorter.opaque(), sorter.translucent()});
    }

    Sorter models(soft);
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        if (separate[i]) {
            continue;
        }
        for (const auto& triangle : level.instanceTriangles(i)) {
            models.add(triangle);
        }
    }
    geometry.models = models.opaque();
    geometry.modelsTranslucent = models.translucent();

    addMeshLines(level, world::MeshKind::Collision, kCollisionColor, geometry.collisionLines);
    addMeshLines(level, world::MeshKind::Camera, kCameraColor, geometry.cameraLines);
    addMarkers(level, geometry.markerLines);
    geometry.houseBounds = meshBounds(level);
    return geometry;
}

}  // namespace garfield::render

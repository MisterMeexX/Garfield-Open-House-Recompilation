#include "world/level.h"

#include <algorithm>
#include <limits>

#include "core/error.h"
#include "core/text.h"
#include "formats/rw_spline.h"
#include "world/script_objects.h"

namespace garfield::world {
namespace {

// Lage eines Atomic-Frames im Modell. Der Wurzel-Frame zählt nicht mit: Er enthält nur die
// Platzierung aus dem 3D-Programm und wird im Spiel durch POS und ROT des Objekts ersetzt.
core::Frame modelFrame(const formats::RwClump& clump, std::size_t index) {
    core::Frame result;
    while (clump.frames[index].parent >= 0) {
        result = result.then(clump.frames[index].local);
        index = static_cast<std::size_t>(clump.frames[index].parent);
    }
    return result;
}

// Geometrien ohne gespeichertes Licht: Das Spiel beleuchtet sie erst zur Laufzeit, ihre
// Vertexfarben fehlen oder sind durchgehend schwarz. Sie werden voll hell dargestellt.
bool needsRuntimeLight(const formats::RwGeometry& geometry) {
    if (geometry.prelight.empty()) {
        return true;
    }
    return (geometry.format & formats::kRwLit) != 0 &&
           std::ranges::all_of(geometry.prelight, [](std::uint32_t color) { return (color & 0x00FFFFFF) == 0; });
}

// Hintere Oberkante eines Modells: dort sitzt das Scharnier eines Truhendeckels.
core::Vec3 rearTopEdge(const std::pmr::vector<formats::RwClump>& clumps) {
    float top = -std::numeric_limits<float>::max();
    float rear = std::numeric_limits<float>::max();
    for (const auto& clump : clumps) {
        for (const auto& atomic : clump.atomics) {
            const auto frame = modelFrame(clump, atomic.frame);
            for (const auto& position : clump.geometries[atomic.geometry].positions) {
                const auto point = frame.point(position);
                top = std::max(top, point.y);
                rear = std::min(rear, point.z);
            }
        }
    }
    return {0.0F, top, rear};
}

}  // namespace

Level::Level(const LevelDescriptor& descriptor)
    : descriptor_(descriptor), geometry_(&arena_), collision_(&arena_), camera_(&arena_), objects_(&arena_),
      textures_(&arena_), worldTextures_(&arena_), models_(&arena_), instances_(&arena_), missingModels_(&arena_),
      files_(&arena_), objectFiles_(&arena_), raceTrack_(&arena_) {}

std::unique_ptr<Level> Level::load(const LevelDescriptor& descriptor, const formats::PakArchive& archive,
                                   const CollectTable& collectables) {
    std::unique_ptr<Level> level(new Level(descriptor));

    level->geometry_ = formats::parseRwWorld(archive.file(descriptor.worldFile), &level->arena_);
    const auto worldTextures = level->addTextures(archive.file(descriptor.worldFile));
    level->bindTextures(level->geometry_.materials.textureNames, worldTextures, level->worldTextures_);
    level->collision_ =formats::parseCollisionMesh(archive.file(descriptor.collisionMesh), &level->arena_);
    level->camera_ = formats::parseCollisionMesh(archive.file(descriptor.cameraMesh), &level->arena_);

    const auto addObjects = [&](std::string_view text, std::string_view apeFile) {
        auto scene = formats::parseApe(text, &level->arena_);
        level->files_.emplace_back(apeFile);
        for (auto& object : scene.objects) {
            level->objectFiles_.push_back(level->files_.size() - 1);
            const auto references = resolveModels(object, apeFile, archive, collectables);
            level->objects_.push_back(std::move(object));
            level->placeModels(level->objects_.size() - 1, references, archive);
        }
    };
    for (const auto name : descriptor.objectFiles) {
        const auto data = archive.file(name);
        addObjects({reinterpret_cast<const char*>(data.data()), data.size()}, name);
    }
    addObjects(scriptObjects(descriptor.id), "script.ape");  // Modelle ab der Archivwurzel

    constexpr std::string_view kRaceTrack = "ai/nermrace.rws";
    if (descriptor.id == kGardenLevel && archive.contains(kRaceTrack)) {
        for (const auto& point : formats::parseRwSpline(archive.file(kRaceTrack)).points) {
            level->raceTrack_.push_back(point);
        }
    }
    constexpr std::string_view kSkyDome = "main/skydome.rws";
    if (descriptor.id == kGardenLevel && archive.contains(kSkyDome)) {
        addObjects("SCENERY_SKY\nNAME \"skydome\"\nMESH \"main/skydome.rws\"\nPOS 0, 0, 0\nEND\n", "main/fgarden1.ape");
    }
    return level;
}

std::vector<std::size_t> Level::addTextures(std::span<const std::byte> file) {
    // Erst in einen Zwischenspeicher lesen, damit Doppelte die Arena nicht füllen.
    std::pmr::monotonic_buffer_resource scratch;
    std::vector<std::size_t> indices;
    for (const auto& texture : formats::parseRwTextures(file, &scratch)) {
        const auto same = std::ranges::find_if(textures_, [&texture](const formats::RwTexture& other) {
            return core::equalsIgnoreCase(other.name, texture.name) && other.addressU == texture.addressU &&
                   other.addressV == texture.addressV && other.levels[0].width == texture.levels[0].width &&
                   other.levels[0].pixels == texture.levels[0].pixels;
        });
        if (same != textures_.end()) {
            indices.push_back(static_cast<std::size_t>(same - textures_.begin()));
            continue;
        }
        formats::RwTexture copy(&arena_);
        copy.name = texture.name;
        copy.addressU = texture.addressU;
        copy.addressV = texture.addressV;
        copy.levels.reserve(texture.levels.size());
        for (const auto& source : texture.levels) {
            formats::RwMipLevel level(&arena_);
            level.width = source.width;
            level.height = source.height;
            level.pixels = source.pixels;
            copy.levels.push_back(std::move(level));
        }
        indices.push_back(textures_.size());
        textures_.push_back(std::move(copy));
    }
    return indices;
}

void Level::bindTextures(const TextureNames& names, std::span<const std::size_t> own,
                         std::pmr::vector<std::size_t>& out) const {
    out.reserve(names.size());
    for (const auto& name : names) {
        const auto matches = [&](std::size_t index) {
            return core::equalsIgnoreCase(textures_[index].name, name);
        };
        std::size_t found = kNoTexture;
        if (!name.empty()) {
            if (const auto local = std::ranges::find_if(own, matches); local != own.end()) {
                found = *local;
            } else {
                for (std::size_t i = 0; i < textures_.size() && found == kNoTexture; ++i) {
                    if (matches(i)) {
                        found = i;
                    }
                }
            }
        }
        out.push_back(found);
    }
}

std::size_t Level::loadModel(std::string_view file, const formats::PakArchive& archive) {
    const auto found = std::ranges::find_if(
        models_, [file](const Model& model) { return core::equalsIgnoreCase(model.file, file); });
    if (found != models_.end()) {
        return static_cast<std::size_t>(found - models_.begin());
    }
    try {
        const auto data = archive.file(file);
        Model model{std::pmr::string(file, &arena_), formats::parseRwClumps(data, &arena_),
                    decltype(Model::textures)(&arena_)};
        const auto own = addTextures(data);
        model.textures.resize(model.clumps.size());
        for (std::size_t clump = 0; clump < model.clumps.size(); ++clump) {
            const auto& geometries = model.clumps[clump].geometries;
            model.textures[clump].resize(geometries.size());
            for (std::size_t i = 0; i < geometries.size(); ++i) {
                bindTextures(geometries[i].materials.textureNames, own, model.textures[clump][i]);
            }
        }
        models_.push_back(std::move(model));
    } catch (const core::FormatError& error) {
        throw core::FormatError(std::string(file) + ": " + error.what());
    }
    return models_.size() - 1;
}

void Level::placeModels(std::size_t object, const ModelReferences& references,
                        const formats::PakArchive& archive) {
    for (const auto& missing : references.missing) {
        missingModels_.emplace_back(missing.c_str());
    }

    const auto& source = objects_[object];
    const auto position = source.vec3("POS");
    if (!position || references.models.empty()) {
        return;
    }
    // Das ROT von AI_PICTURE ist eine einzelne Zahl für die Schieflage und bleibt unberücksichtigt.
    const auto rotation = source.type == "AI_PICTURE" ? std::nullopt : source.vec3("ROT");
    const auto frame = core::eulerFrame(rotation.value_or(core::Vec3{}), *position);

    std::size_t previous = 0;
    for (const auto& reference : references.models) {
        const auto model = loadModel(reference.file, archive);
        Instance instance{object, model, frame};
        if (reference.mount == ModelMount::ChestLid) {
            instance.frame.position = frame.point(rearTopEdge(models_[previous].clumps));
        }
        instances_.push_back(instance);
        previous = model;
    }
}

std::vector<core::Vec3> Level::raceTrack() const {
    std::vector<core::Vec3> track;
    for (const auto& point : raceTrack_) {
        track.push_back(root_.point(point));
    }
    return track;
}

ModelInstance Level::instance(std::size_t index) const {
    const auto& source = instances_.at(index);
    return {source.object, models_[source.model].file};
}

std::vector<GeometryTriangle> Level::instanceTriangles(std::size_t index) const {
    const auto& placed = instances_.at(index);

    std::vector<GeometryTriangle> result;
    const auto& model = models_[placed.model];
    for (std::size_t c = 0; c < model.clumps.size(); ++c) {
        const auto& clump = model.clumps[c];
        for (const auto& atomic : clump.atomics) {
            const auto& geometry = clump.geometries[atomic.geometry];
            const auto frame = modelFrame(clump, atomic.frame).then(placed.frame);
            const bool unlit = needsRuntimeLight(geometry);
            for (const auto& triangle : geometry.triangles) {
                GeometryTriangle out;
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const std::size_t vertex = triangle.indices[corner];
                    out.vertices[corner] = root_.point(frame.point(geometry.positions[vertex]));
                    if (!geometry.normals.empty()) {
                        out.normals[corner] = root_.direction(frame.direction(geometry.normals[vertex]));
                    }
                    if (!geometry.texCoords.empty()) {
                        out.texCoords[corner] = geometry.texCoords[vertex];
                    }
                    out.prelight[corner] = unlit ? 0xFFFFFFFF : geometry.prelight[vertex];
                }
                out.texture = geometry.materials.textureNames[triangle.material];
                out.textureIndex = model.textures[c][atomic.geometry][triangle.material];
                out.materialColor = geometry.materials.colors[triangle.material];
                result.push_back(out);
            }
        }
    }
    return result;
}

Box Level::instanceLocalBounds(std::size_t index) const {
    constexpr float huge = std::numeric_limits<float>::max();
    core::Vec3 low{huge, huge, huge};
    core::Vec3 high{-huge, -huge, -huge};
    for (const auto& clump : models_[instances_.at(index).model].clumps) {
        for (const auto& atomic : clump.atomics) {
            const auto frame = modelFrame(clump, atomic.frame);
            for (const auto& position : clump.geometries[atomic.geometry].positions) {
                const auto point = frame.point(position);
                low = {std::min(low.x, point.x), std::min(low.y, point.y), std::min(low.z, point.z)};
                high = {std::max(high.x, point.x), std::max(high.y, point.y), std::max(high.z, point.z)};
            }
        }
    }
    if (low.x > high.x) {
        return {};
    }
    return {(low + high) * 0.5F, (high - low) * 0.5F};
}

core::Vec3 Level::vertex(MeshKind kind, std::size_t index) const {
    return root_.point(mesh(kind).vertices.at(index));
}

WorldTriangle Level::triangle(MeshKind kind, std::size_t index) const {
    const auto& source = mesh(kind).triangles.at(index);

    WorldTriangle result;
    for (std::size_t corner = 0; corner < result.vertices.size(); ++corner) {
        result.vertices[corner] = vertex(kind, source.indices[corner]);
    }
    result.normal = root_.direction(source.normal);
    result.attribute = source.attribute;
    result.flags = source.flags;

    // Die Box wird aus den transformierten Ecken neu bestimmt, damit sie bei jedem Winkel eng bleibt.
    const auto& [a, b, c] = result.vertices;
    const core::Vec3 low{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})};
    const core::Vec3 high{std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})};
    result.center = (low + high) * 0.5F;
    result.halfExtent = (high - low) * 0.5F;
    return result;
}

GeometryTriangle Level::sectorTriangle(std::size_t sector, std::size_t index) const {
    const auto& source = geometry_.sectors.at(sector);
    const auto& triangle = source.triangles.at(index);

    GeometryTriangle result;
    for (std::size_t corner = 0; corner < 3; ++corner) {
        const std::size_t vertex = triangle.indices[corner];
        result.vertices[corner] = root_.point(source.positions[vertex]);
        if (!source.normals.empty()) {
            result.normals[corner] = root_.direction(source.normals[vertex]);
        }
        if (!source.texCoords.empty()) {
            result.texCoords[corner] = source.texCoords[vertex];
        }
        if (!source.prelight.empty()) {
            result.prelight[corner] = source.prelight[vertex];
        }
    }
    result.texture = geometry_.materials.textureNames[triangle.material];
    result.textureIndex = worldTextures_[triangle.material];
    result.materialColor = geometry_.materials.colors[triangle.material];
    return result;
}

Box Level::sectorBox(std::size_t sector) const {
    const auto& source = geometry_.sectors.at(sector);
    return {root_.point((source.boxMin + source.boxMax) * 0.5F),
            root_.extent((source.boxMax - source.boxMin) * 0.5F)};
}

BspPlane Level::bspPlane(std::size_t node) const {
    const auto& source = geometry_.nodes.at(node);
    const core::Vec3 axis{source.axis == formats::RwAxis::X ? 1.0F : 0.0F,
                          source.axis == formats::RwAxis::Y ? 1.0F : 0.0F,
                          source.axis == formats::RwAxis::Z ? 1.0F : 0.0F};
    const core::Vec3 normal = root_.direction(axis);
    const float offset = core::dot(normal, root_.translation());
    return {normal,
            source.split + offset,
            source.leftValue + offset,
            source.rightValue + offset,
            source.left,
            source.right};
}

std::vector<std::size_t> Level::sectorsAt(core::Vec3 point, float tolerance) const {
    std::vector<std::size_t> found;
    std::vector<formats::RwBspChild> pending{geometry_.root};
    while (!pending.empty()) {
        const auto child = pending.back();
        pending.pop_back();
        if (child.isSector) {
            found.push_back(child.index);
            continue;
        }
        const auto plane = bspPlane(child.index);
        const float distance = core::dot(plane.normal, point);
        if (distance <= plane.leftValue + tolerance) {
            pending.push_back(plane.left);
        }
        if (distance >= plane.rightValue - tolerance) {
            pending.push_back(plane.right);
        }
    }
    return found;
}

Placement Level::placement(std::size_t index) const {
    const auto& object = objects_.at(index);

    const auto point = [this](std::optional<core::Vec3> v) {
        return v ? std::optional(root_.point(*v)) : std::nullopt;
    };
    const auto extent = [this](std::optional<core::Vec3> v) {
        return v ? std::optional(root_.extent(*v)) : std::nullopt;
    };
    const auto direction = [this](std::optional<core::Vec3> v) {
        return v ? std::optional(root_.direction(*v)) : std::nullopt;
    };

    Placement result;
    result.type = object.type;
    result.name = object.name();
    result.file = files_.at(objectFiles_.at(index));
    result.position = point(object.vec3("POS"));
    if (object.type == "AI_PICTURE") {
        result.pictureRotation = object.number("ROT");
    } else {
        result.localRotation = object.vec3("ROT");
    }
    result.rootYawDegrees = root_.yawDegrees();
    result.smoke = point(object.vec3("SMOKE"));
    // SIZE hat bei manchen Typen nur zwei Werte (Partikelgröße), das ist keine räumliche Box.
    if (object.type != "AI_PARTICLE") {
        result.size = extent(object.vec3("SIZE"));
    }
    result.emitSize = extent(object.vec3("EMIT_SIZE"));
    result.velocity = direction(object.vec3("VEL"));
    result.source = &object;
    return result;
}

}  // namespace garfield::world

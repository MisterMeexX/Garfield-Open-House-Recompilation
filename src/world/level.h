#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/math.h"
#include "formats/ape_scene.h"
#include "formats/collision_mesh.h"
#include "formats/pak_archive.h"
#include "formats/rw_clump.h"
#include "formats/rw_texture.h"
#include "formats/rw_world.h"
#include "world/level_catalog.h"
#include "world/model_resolver.h"

namespace garfield::world {

enum class MeshKind { Collision, Camera };

struct WorldTriangle {
    std::array<core::Vec3, 3> vertices;
    core::Vec3 normal;
    core::Vec3 center;
    core::Vec3 halfExtent;
    std::uint32_t attribute = 0;
    std::uint32_t flags = 0;
};

inline constexpr std::size_t kNoTexture = static_cast<std::size_t>(-1);

// Dreieck der statischen RenderWare-Welt oder eines Objektmodells.
struct GeometryTriangle {
    std::array<core::Vec3, 3> vertices;
    std::array<core::Vec3, 3> normals;  // null, wenn die Quelle keine Normalen hat
    std::array<formats::RwTexCoord, 3> texCoords{};
    std::array<std::uint32_t, 3> prelight{};
    std::string_view texture;                // Name aus dem Material
    std::size_t textureIndex = kNoTexture;   // für Level::texture()
    std::uint32_t materialColor = 0xFFFFFFFF;  // RGBA
};

struct Box {
    core::Vec3 center;
    core::Vec3 halfExtent;
};

// BSP-Knoten in Weltkoordinaten. Mit d = dot(normal, punkt) gilt: links d <= leftValue,
// rechts d >= rightValue. Nach einer Drehung ist die Ebene nicht mehr achsparallel.
struct BspPlane {
    core::Vec3 normal;
    float split = 0.0F;
    float leftValue = 0.0F;
    float rightValue = 0.0F;
    formats::RwBspChild left;
    formats::RwBspChild right;
};

// Ein .ape-Objekt in Weltkoordinaten. Fehlende Eigenschaften bleiben leer.
struct Placement {
    std::string_view type;
    std::string_view name;
    std::string_view file;                    // Objektdatei im Archiv, also der Raum
    std::optional<core::Vec3> position;       // POS
    std::optional<core::Vec3> localRotation;  // ROT in Grad, relativ zum Root-Node
    float rootYawDegrees = 0.0F;              // zusätzliche Drehung durch den Root-Node
    std::optional<float> pictureRotation;     // AI_PICTURE: ROT ist eine einzelne, lokale Zahl
    std::optional<core::Vec3> smoke;          // SMOKE: zweite Weltposition
    std::optional<core::Vec3> size;           // SIZE
    std::optional<core::Vec3> emitSize;       // EMIT_SIZE
    std::optional<core::Vec3> velocity;       // VEL
    const formats::ApeObject* source = nullptr;
};

// Ein platziertes Modell: welches Objekt es zeigt und aus welcher Datei es stammt.
struct ModelInstance {
    std::size_t object = 0;  // Index für placement()
    std::string_view file;
};

// Ein geladenes Level mit eigener Speicher-Arena und eigenem Root-Node.
//
// Die Quelldaten bleiben unverändert. Weltkoordinaten entstehen erst beim Zugriff durch den
// Root-Transform, der damit für alle Koordinaten-Quellen gleichermaßen gilt.
// Noch nicht enthalten: Animationen, Kollisions-Plugin der Welt und separate Kulissen (Skydome).
class Level {
public:
    // `collectables` ordnet COLLECTABLE-Objekten ihre Modelle zu; ohne Tabelle fehlen diese.
    static std::unique_ptr<Level> load(const LevelDescriptor& descriptor, const formats::PakArchive& archive,
                                       const CollectTable& collectables = {});

    Level(const Level&) = delete;
    Level& operator=(const Level&) = delete;

    const LevelDescriptor& descriptor() const { return descriptor_; }

    const core::Transform& rootTransform() const { return root_; }
    void setRootTransform(const core::Transform& transform) { root_ = transform; }

    std::size_t triangleCount(MeshKind kind) const { return mesh(kind).triangles.size(); }
    std::size_t vertexCount(MeshKind kind) const { return mesh(kind).vertices.size(); }
    core::Vec3 vertex(MeshKind kind, std::size_t index) const;
    WorldTriangle triangle(MeshKind kind, std::size_t index) const;

    std::size_t sectorCount() const { return geometry_.sectors.size(); }
    std::size_t sectorTriangleCount(std::size_t sector) const {
        return geometry_.sectors.at(sector).triangles.size();
    }
    GeometryTriangle sectorTriangle(std::size_t sector, std::size_t index) const;
    Box sectorBox(std::size_t sector) const;

    formats::RwBspChild bspRoot() const { return geometry_.root; }
    std::size_t bspNodeCount() const { return geometry_.nodes.size(); }
    BspPlane bspPlane(std::size_t node) const;
    // Alle Sektoren, deren BSP-Bereich den Weltpunkt enthält (Bereiche überlappen sich).
    std::vector<std::size_t> sectorsAt(core::Vec3 point, float tolerance = 0.0F) const;

    std::size_t objectCount() const { return objects_.size(); }
    Placement placement(std::size_t index) const;

    // Odies Startplatz in Weltkoordinaten (Root-Transform eingerechnet), falls es hier einen Odie gibt.
    std::optional<core::Vec3> odieStart() const {
        return descriptor_.odieStart ? std::optional(root_.point(*descriptor_.odieStart)) : std::nullopt;
    }

    // Stützpunkte der Rennstrecke in Weltkoordinaten; leer außer im Garten.
    std::vector<core::Vec3> raceTrack() const;

    std::size_t instanceCount() const { return instances_.size(); }
    ModelInstance instance(std::size_t index) const;
    // Alle Dreiecke eines platzierten Modells in Weltkoordinaten.
    std::vector<GeometryTriangle> instanceTriangles(std::size_t index) const;
    // Hülle des Modells in seinem eigenen System, also ohne Platzierung.
    Box instanceLocalBounds(std::size_t index) const;
    // Punkt aus dem System des Modells in Weltkoordinaten.
    core::Vec3 instancePoint(std::size_t index, core::Vec3 local) const {
        return root_.point(instances_.at(index).frame.point(local));
    }
    // Alle Texturen des Levels, inhaltsgleiche nur einmal.
    std::size_t textureCount() const { return textures_.size(); }
    const formats::RwTexture& texture(std::size_t index) const { return textures_.at(index); }

    // Verlangte, aber nicht gefundene Modelle (Angabe aus den Daten).
    std::span<const std::pmr::string> missingModels() const { return missingModels_; }

private:
    struct Model {
        std::pmr::string file;
        std::pmr::vector<formats::RwClump> clumps;
        // Je Clump und Geometrie: Material-Index -> Textur-Index
        std::pmr::vector<std::pmr::vector<std::pmr::vector<std::size_t>>> textures;
    };
    struct Instance {
        std::size_t object = 0;
        std::size_t model = 0;
        core::Frame frame;  // Modell -> Level, noch ohne Root-Transform
    };

    explicit Level(const LevelDescriptor& descriptor);

    using TextureNames = std::pmr::vector<std::pmr::string>;

    // Nimmt die Texturen einer Datei auf; Rückgabe sind ihre Indizes in textures_.
    std::vector<std::size_t> addTextures(std::span<const std::byte> file);
    // Sucht jeden Namen zuerst unter den Texturen der eigenen Datei, sonst im ganzen Level.
    void bindTextures(const TextureNames& names, std::span<const std::size_t> own,
                      std::pmr::vector<std::size_t>& out) const;

    std::size_t loadModel(std::string_view file, const formats::PakArchive& archive);
    void placeModels(std::size_t object, const ModelReferences& references, const formats::PakArchive& archive);

    const formats::CollisionMesh& mesh(MeshKind kind) const {
        return kind == MeshKind::Collision ? collision_ : camera_;
    }

    // Reihenfolge beachten: Die Arena muss alle Container überleben.
    std::pmr::monotonic_buffer_resource arena_;
    LevelDescriptor descriptor_;
    core::Transform root_;
    formats::RwWorld geometry_;
    formats::CollisionMesh collision_;
    formats::CollisionMesh camera_;
    std::pmr::vector<formats::ApeObject> objects_;
    std::pmr::vector<formats::RwTexture> textures_;
    std::pmr::vector<std::size_t> worldTextures_;  // Material-Index der Welt -> Textur-Index
    std::pmr::vector<Model> models_;  // jede Datei nur einmal
    std::pmr::vector<Instance> instances_;
    std::pmr::vector<std::pmr::string> missingModels_;
    std::pmr::vector<std::pmr::string> files_;     // gelesene Objektdateien
    std::pmr::vector<std::size_t> objectFiles_;   // je Objekt: Index in files_
    std::pmr::vector<core::Vec3> raceTrack_;  // im eigenen System, ohne Root-Transform
};

}  // namespace garfield::world

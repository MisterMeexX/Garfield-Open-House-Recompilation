#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/math.h"
#include "world/balls.h"
#include "world/decor.h"
#include "world/doors.h"
#include "world/level.h"

namespace garfield::render {

struct Vertex {
    core::Vec3 position;
    std::uint32_t color = 0xFFFFFFFF;  // R im niederwertigsten Byte; Alpha = Deckkraft des Materials
    float u = 0.0F;
    float v = 0.0F;
};

struct Bounds {
    core::Vec3 min;
    core::Vec3 max;
};

// Zusammenhängender Abschnitt einer Dreiecksliste mit derselben Textur.
struct Batch {
    std::size_t texture = world::kNoTexture;  // Index in LevelGeometry::textures
    std::size_t first = 0;                    // erster Vertex
    std::size_t count = 0;
};

struct TriangleList {
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;  // decken `vertices` lückenlos ab
};

// Ein Türmodell in geschlossener Lage; bewegt wird es beim Zeichnen um die Achse durch `hinge`.
struct DoorGeometry {
    core::Vec3 hinge;
    TriangleList opaque;
    TriangleList translucent;
};

// Ein Gegenstand, der je nach Spielstand zu sehen ist oder nicht.
struct ItemGeometry {
    TriangleList opaque;
    TriangleList translucent;
};

// Dekoration, die sich um eine Achse dreht (Uhrzeiger, schwankende Pflanzen).
struct DecorGeometry {
    core::Vec3 pivot;
    core::Vec3 axis;
    TriangleList opaque;
    TriangleList translucent;
};

// Weltflächen, die nur Stellvertreter sind: Sie entfallen, sobald das Level `hiddenBy` mitgezeigt wird.
struct StandInGeometry {
    int hiddenBy = 0;
    TriangleList opaque;
    TriangleList translucent;
};

// Zeichenfertige Listen eines Levels, ohne Bezug zu einer Grafik-API.
struct LevelGeometry {
    int level = 0;        // Level-ID
    TriangleList world;   // Vertexfarbe = gebackene Beleuchtung mal Materialfarbe
    TriangleList models;  // Objektmodelle ohne Türen
    // Durchscheinende Flächen (Glas, Wasser, Lichtstrahlen), nach allem Deckenden zu zeichnen.
    TriangleList worldTranslucent;
    TriangleList modelsTranslucent;
    std::vector<DoorGeometry> doors;  // in der Reihenfolge von world::findDoors()
    std::vector<ItemGeometry> pickups;  // in der Reihenfolge von world::findPickups()
    std::vector<ItemGeometry> returns;  // in der Reihenfolge von world::findReturnSpots()
    std::vector<ItemGeometry> balls;     // in der Reihenfolge von world::findBalls()
    std::vector<ItemGeometry> movables;  // in Ausgangslage, Reihenfolge von world::findMovables()
    std::vector<DecorGeometry> decor;  // in der Reihenfolge von world::findDecor()
    std::vector<StandInGeometry> standIns;  // nicht in `world` enthalten
    // Verweise ins Level; gültig, solange dieses geladen ist.
    std::vector<const formats::RwTexture*> textures;

    std::vector<Vertex> collisionLines;  // Linienliste
    std::vector<Vertex> cameraLines;     // Linienliste
    std::vector<Vertex> markerLines;     // Linienliste: Portale und Objekte ohne Modell
    Bounds houseBounds;                  // Hülle des Kollisionsmeshes
};

// Hat die Textur nennenswert weiche Übergänge (Rauch, Schmutz)? Sonst ist ihr Alpha nur ein
// harter Ausschnitt (Blätter, Zäune), der ohne Blending gezeichnet werden kann.
bool hasSoftAlpha(const formats::RwTexture& texture);

// Liste für die bewegte Figur: Ihre Dreiecke liegen in ihrem eigenen System und werden mit
// `placement` in die Welt gestellt.
TriangleList buildFigure(std::span<const world::GeometryTriangle> triangles, const core::Transform& placement);

// Hängt `more` an `list` an.
void append(TriangleList& list, const TriangleList& more);

// Alle Koordinaten kommen aus `level` und enthalten damit dessen Root-Transform.
// `allDoors` sind die Türen aller gemeinsam gezeigten Level (siehe world::findStandIns).
LevelGeometry buildLevelGeometry(const world::Level& level, std::span<const world::DoorCopy> allDoors = {});

}  // namespace garfield::render

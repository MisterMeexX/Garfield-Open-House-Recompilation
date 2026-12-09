#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "core/math.h"
namespace garfield::world {

// Welche Dateien eines Archivs zu einem Level gehören.
struct LevelDescriptor {
    int id = 0;  // Wert von AI_PORTAL LEVEL
    std::string_view name;
    std::string_view archive;
    std::string_view worldFile;  // RenderWare-Welt mit BSP
    std::string_view collisionMesh;
    std::string_view cameraMesh;
    std::span<const std::string_view> objectFiles;
    // Wo das Programm Odie in diesem Level erzeugt (feste Zahlen in den Ladefunktionen, 0x3B-0x41 ff.),
    // im eigenen System des Levels; leer, wenn dort kein Odie vorkommt.
    std::optional<core::Vec3> odieStart{};
};

// Alle begehbaren Level. Die .ape-Listen entsprechen den Pfaden im Spiel-ELF.
std::span<const LevelDescriptor> levelCatalog();

}  // namespace garfield::world

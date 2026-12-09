#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <span>
#include <vector>

#include "core/math.h"
#include "formats/rw_common.h"

namespace garfield::formats {

struct RwFrame {
    core::Frame local;  // relativ zum Eltern-Frame
    std::int32_t parent = -1;  // -1 = Wurzel; Eltern stehen immer vor ihren Kindern
};

// Bindung eines Vertex an bis zu vier Knochen.
struct RwSkinVertex {
    std::array<std::uint8_t, 4> bones{};
    std::array<float, 4> weights{};
};

struct RwGeometry {
    explicit RwGeometry(std::pmr::memory_resource* memory)
        : materials(memory), positions(memory), normals(memory), prelight(memory), texCoords(memory),
          triangles(memory), skin(memory), inverseBind(memory) {}

    std::uint32_t format = 0;  // kRw...-Flags
    RwMaterialList materials;
    std::pmr::vector<core::Vec3> positions;
    std::pmr::vector<core::Vec3> normals;      // ggf. leer
    std::pmr::vector<std::uint32_t> prelight;  // RGBA, ggf. leer
    std::pmr::vector<RwTexCoord> texCoords;    // erster UV-Satz, ggf. leer
    std::pmr::vector<RwTriangle> triangles;
    std::pmr::vector<RwSkinVertex> skin;     // je Vertex; leer = starr
    std::pmr::vector<core::Frame> inverseBind;  // je Knochen: Modell -> Knochen in der Bindepose
};

// Zeichenbares Teil eines Modells: eine Geometrie an einem Frame.
struct RwAtomic {
    std::uint32_t frame = 0;
    std::uint32_t geometry = 0;
};

// Modell (RpClump) so, wie es in der Datei steht. Animationen und Texturdaten lesen
// rw_animation und rw_texture.
struct RwClump {
    explicit RwClump(std::pmr::memory_resource* memory)
        : frames(memory), geometries(memory), atomics(memory), boneParents(memory) {}

    std::pmr::vector<RwFrame> frames;
    std::pmr::vector<RwGeometry> geometries;
    std::pmr::vector<RwAtomic> atomics;
    // Skelett (RpHAnim): je Knochen der übergeordnete, -1 = Wurzel. Eltern stehen vor ihren Kindern.
    std::pmr::vector<std::int32_t> boneParents;
};

// Alle Clumps einer .rws-Datei. Reine Licht-Clumps haben keine Atomics.
// Wirft FormatError, wenn die Datei keinen Clump enthält.
std::pmr::vector<RwClump> parseRwClumps(std::span<const std::byte> file, std::pmr::memory_resource* memory);

}  // namespace garfield::formats

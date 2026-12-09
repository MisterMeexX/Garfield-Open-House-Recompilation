#include "formats/rw_clump.h"

#include "formats/rw_stream.h"

namespace garfield::formats {
namespace {

// RpHAnim speichert den Baum als Folge: PUSH merkt sich den Elternknochen für ein Geschwister,
// POP kehrt dorthin zurück.
void readHierarchy(std::span<const std::byte> data, RwClump& clump) {
    constexpr std::uint32_t kPop = 1;
    constexpr std::uint32_t kPush = 2;
    core::ByteReader reader(data);
    reader.read<std::uint32_t>();  // Version
    reader.read<std::uint32_t>();  // Knoten-ID des Frames
    const std::size_t count = reader.read<std::uint32_t>();
    if (count == 0) {
        return;
    }
    reader.read<std::uint32_t>();  // Flags
    reader.read<std::uint32_t>();  // Größe eines Schlüsselbilds
    if (count > reader.remaining() / 12) {
        throw core::FormatError("RenderWare: Skelett ist abgeschnitten");
    }
    std::int32_t parent = -1;
    std::vector<std::int32_t> stack;
    for (std::size_t i = 0; i < count; ++i) {
        reader.read<std::uint32_t>();  // Knoten-ID
        reader.read<std::uint32_t>();  // Index
        const auto flags = reader.read<std::uint32_t>();
        clump.boneParents.push_back(parent);
        if (flags & kPush) {
            stack.push_back(parent);
        }
        parent = static_cast<std::int32_t>(i);
        if (flags & kPop) {
            parent = stack.empty() ? -1 : stack.back();
            if (!stack.empty()) {
                stack.pop_back();
            }
        }
    }
}

void readFrames(std::span<const std::byte> list, RwClump& clump) {
    RwChunkReader chunks(list);
    core::ByteReader reader(chunks.expect(RwChunkType::Struct).data);
    const std::size_t count = reader.read<std::uint32_t>();
    if (count > reader.remaining() / 56) {
        throw core::FormatError("RenderWare: Frame-Liste ist abgeschnitten");
    }
    clump.frames.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        RwFrame frame;
        frame.local.right = reader.readVec3();
        frame.local.up = reader.readVec3();
        frame.local.at = reader.readVec3();
        frame.local.position = reader.readVec3();
        frame.parent = reader.read<std::int32_t>();
        reader.read<std::uint32_t>();  // interne Matrix-Flags
        if (frame.parent < -1 || frame.parent >= static_cast<std::int32_t>(i)) {
            throw core::FormatError("RenderWare: ungültiger Eltern-Frame");
        }
        clump.frames.push_back(frame);
    }
    // Je Frame eine Erweiterung; eine davon trägt das Skelett.
    while (const auto extension = chunks.next()) {
        if (extension->type != RwChunkType::Extension) {
            continue;
        }
        RwChunkReader plugins(extension->data);
        while (const auto plugin = plugins.next()) {
            if (plugin->type == RwChunkType::HAnim) {
                readHierarchy(plugin->data, clump);
            }
        }
    }
}

void readSkin(std::span<const std::byte> data, RwGeometry& geometry) {
    core::ByteReader reader(data);
    const auto bones = reader.read<std::uint8_t>();
    const auto used = reader.read<std::uint8_t>();
    reader.read<std::uint8_t>();  // Gewichte je Vertex
    reader.read<std::uint8_t>();
    if (used == 0) {
        throw core::FormatError("RenderWare: altes Skin-Format wird nicht unterstützt");
    }
    reader.bytes(used);
    geometry.skin.resize(geometry.positions.size());
    for (auto& vertex : geometry.skin) {
        for (auto& bone : vertex.bones) {
            bone = reader.read<std::uint8_t>();
            if (bone >= bones) {
                throw core::FormatError("RenderWare: Knochen-Index außerhalb des Bereichs");
            }
        }
    }
    for (auto& vertex : geometry.skin) {
        for (auto& weight : vertex.weights) {
            weight = reader.read<float>();
        }
    }
    geometry.inverseBind.resize(bones);
    for (auto& matrix : geometry.inverseBind) {
        // Eine RwMatrix: vier Zeilen zu je drei Werten und einem Füllwert.
        for (core::Vec3* row : {&matrix.right, &matrix.up, &matrix.at, &matrix.position}) {
            *row = reader.readVec3();
            reader.read<std::uint32_t>();
        }
    }
}

RwGeometry readGeometry(std::span<const std::byte> data, std::pmr::memory_resource* memory) {
    RwChunkReader chunks(data);
    core::ByteReader reader(chunks.expect(RwChunkType::Struct).data);
    const auto format = reader.read<std::uint32_t>();
    const std::size_t triangleCount = reader.read<std::uint32_t>();
    const std::size_t vertexCount = reader.read<std::uint32_t>();
    const auto morphTargets = reader.read<std::uint32_t>();
    if (format & kRwNative) {
        throw core::FormatError("RenderWare: PS2-native Geometrie wird nicht unterstützt");
    }
    if (morphTargets != 1) {
        throw core::FormatError("RenderWare: Morph-Targets werden nicht unterstützt");
    }
    // Zahlen vor der Allokation gegen die vorhandenen Daten prüfen.
    if (vertexCount > reader.remaining() / 12 || triangleCount > reader.remaining() / 8) {
        throw core::FormatError("RenderWare: Geometrie ist abgeschnitten");
    }

    RwGeometry geometry(memory);
    geometry.format = format;
    geometry.materials = readMaterialList(chunks.expect(RwChunkType::MaterialList).data, memory);

    if (format & kRwPrelit) {
        geometry.prelight.reserve(vertexCount);
        for (std::size_t i = 0; i < vertexCount; ++i) {
            geometry.prelight.push_back(reader.read<std::uint32_t>());
        }
    }
    for (std::uint32_t set = 0; set < rwTexCoordSets(format); ++set) {
        for (std::size_t i = 0; i < vertexCount; ++i) {
            const auto u = reader.read<float>();
            const auto v = reader.read<float>();
            if (set == 0) {
                geometry.texCoords.push_back({u, v});
            }
        }
    }

    geometry.triangles.reserve(triangleCount);
    for (std::size_t i = 0; i < triangleCount; ++i) {
        // Dateireihenfolge einer RpTriangle: Ecke 2, Ecke 1, Material, Ecke 3.
        RwTriangle triangle;
        triangle.indices[1] = reader.read<std::uint16_t>();
        triangle.indices[0] = reader.read<std::uint16_t>();
        triangle.material = reader.read<std::uint16_t>();
        triangle.indices[2] = reader.read<std::uint16_t>();
        if (triangle.material >= geometry.materials.textureNames.size()) {
            throw core::FormatError("RenderWare: Material-Index außerhalb des Bereichs");
        }
        for (const auto index : triangle.indices) {
            if (index >= vertexCount) {
                throw core::FormatError("RenderWare: Vertex-Index außerhalb des Bereichs");
            }
        }
        geometry.triangles.push_back(triangle);
    }

    reader.bytes(16);  // Hüllkugel
    const bool hasPositions = reader.read<std::uint32_t>() != 0;
    const bool hasNormals = reader.read<std::uint32_t>() != 0;
    if (!hasPositions) {
        throw core::FormatError("RenderWare: Geometrie ohne Positionen");
    }
    geometry.positions.reserve(vertexCount);
    for (std::size_t i = 0; i < vertexCount; ++i) {
        geometry.positions.push_back(reader.readVec3());
    }
    if (hasNormals) {
        geometry.normals.reserve(vertexCount);
        for (std::size_t i = 0; i < vertexCount; ++i) {
            geometry.normals.push_back(reader.readVec3());
        }
    }
    if (reader.remaining() != 0) {
        throw core::FormatError("RenderWare: Geometriegröße passt nicht zum Format");
    }
    if (const auto extension = chunks.find(RwChunkType::Extension)) {
        RwChunkReader plugins(extension->data);
        while (const auto plugin = plugins.next()) {
            if (plugin->type == RwChunkType::Skin) {
                readSkin(plugin->data, geometry);
            }
        }
    }
    return geometry;
}

void readGeometries(std::span<const std::byte> list, RwClump& clump, std::pmr::memory_resource* memory) {
    RwChunkReader chunks(list);
    core::ByteReader reader(chunks.expect(RwChunkType::Struct).data);
    const auto count = reader.read<std::uint32_t>();
    for (std::uint32_t i = 0; i < count; ++i) {
        clump.geometries.push_back(readGeometry(chunks.expect(RwChunkType::Geometry).data, memory));
    }
}

RwClump readClump(std::span<const std::byte> data, std::pmr::memory_resource* memory) {
    RwClump clump(memory);
    RwChunkReader chunks(data);
    while (const auto chunk = chunks.next()) {
        if (chunk->type == RwChunkType::FrameList) {
            readFrames(chunk->data, clump);
        } else if (chunk->type == RwChunkType::GeometryList) {
            readGeometries(chunk->data, clump, memory);
        } else if (chunk->type == RwChunkType::Atomic) {
            core::ByteReader reader(RwChunkReader(chunk->data).expect(RwChunkType::Struct).data);
            RwAtomic atomic;
            atomic.frame = reader.read<std::uint32_t>();
            atomic.geometry = reader.read<std::uint32_t>();
            if (atomic.frame >= clump.frames.size() || atomic.geometry >= clump.geometries.size()) {
                throw core::FormatError("RenderWare: Atomic verweist ins Leere");
            }
            clump.atomics.push_back(atomic);
        }
    }
    return clump;
}

}  // namespace

std::pmr::vector<RwClump> parseRwClumps(std::span<const std::byte> file, std::pmr::memory_resource* memory) {
    std::pmr::vector<RwClump> clumps(memory);
    RwChunkReader chunks(file);
    while (const auto chunk = chunks.next()) {
        if (chunk->type == RwChunkType::Clump) {
            clumps.push_back(readClump(chunk->data, memory));
        }
    }
    if (clumps.empty()) {
        throw core::FormatError("RenderWare: Datei enthält keinen Clump");
    }
    return clumps;
}

}  // namespace garfield::formats

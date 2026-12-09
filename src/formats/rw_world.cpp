#include "formats/rw_world.h"

#include "formats/rw_stream.h"

namespace garfield::formats {
namespace {

constexpr int kMaxDepth = 64;  // Schutz gegen beschädigte Daten

struct WorldHeader {
    std::uint32_t rootIsSector = 0;
    std::uint32_t triangleCount = 0;
    std::uint32_t vertexCount = 0;
    std::uint32_t nodeCount = 0;
    std::uint32_t sectorCount = 0;
    std::uint32_t format = 0;
};

WorldHeader readHeader(std::span<const std::byte> data) {
    core::ByteReader reader(data);
    WorldHeader header;
    header.rootIsSector = reader.read<std::uint32_t>();
    reader.readVec3();  // inverser Ursprung, in allen Welten des Spiels null
    header.triangleCount = reader.read<std::uint32_t>();
    header.vertexCount = reader.read<std::uint32_t>();
    header.nodeCount = reader.read<std::uint32_t>();
    header.sectorCount = reader.read<std::uint32_t>();
    reader.read<std::uint32_t>();  // Größe der Kollisionssektoren
    header.format = reader.read<std::uint32_t>();
    return header;
}

class SectorParser {
public:
    SectorParser(const WorldHeader& header, RwWorld& world, std::pmr::memory_resource* memory)
        : header_(header), world_(world), memory_(memory) {}

    RwBspChild parse(const RwChunk& chunk, int depth) {
        if (depth > kMaxDepth) {
            throw core::FormatError("RenderWare: BSP zu tief");
        }
        if (chunk.type == RwChunkType::AtomicSector) {
            return parseSector(chunk.data);
        }
        if (chunk.type == RwChunkType::PlaneSector) {
            return parseNode(chunk.data, depth);
        }
        throw core::FormatError("RenderWare: unbekannter BSP-Knoten");
    }

private:
    RwBspChild parseNode(std::span<const std::byte> data, int depth) {
        RwChunkReader chunks(data);
        core::ByteReader reader(chunks.expect(RwChunkType::Struct).data);

        RwBspNode node;
        const auto axis = reader.read<std::uint32_t>();
        if (axis != 0 && axis != 4 && axis != 8) {
            throw core::FormatError("RenderWare: ungültige BSP-Achse");
        }
        node.axis = static_cast<RwAxis>(axis);
        node.split = reader.read<float>();
        const bool leftIsSector = reader.read<std::uint32_t>() != 0;
        const bool rightIsSector = reader.read<std::uint32_t>() != 0;
        node.leftValue = reader.read<float>();
        node.rightValue = reader.read<float>();

        // Platz vor den Kindern belegen, damit die Wurzel den Index 0 erhält.
        const auto index = static_cast<std::uint32_t>(world_.nodes.size());
        world_.nodes.push_back(node);

        const auto childType = [](bool sector) {
            return sector ? RwChunkType::AtomicSector : RwChunkType::PlaneSector;
        };
        const auto left = parse(chunks.expect(childType(leftIsSector)), depth + 1);
        const auto right = parse(chunks.expect(childType(rightIsSector)), depth + 1);
        world_.nodes[index].left = left;
        world_.nodes[index].right = right;
        return {false, index};
    }

    RwBspChild parseSector(std::span<const std::byte> data) {
        RwChunkReader chunks(data);
        core::ByteReader reader(chunks.expect(RwChunkType::Struct).data);

        const std::size_t materialBase = reader.read<std::uint32_t>();
        const std::size_t triangleCount = reader.read<std::uint32_t>();
        const std::size_t vertexCount = reader.read<std::uint32_t>();

        RwSector sector(memory_);
        sector.boxMin = reader.readVec3();
        sector.boxMax = reader.readVec3();
        reader.bytes(8);  // ungenutzt

        // Zahlen vor der Allokation gegen die vorhandenen Daten prüfen.
        if (vertexCount > reader.remaining() / 12 || triangleCount > reader.remaining() / 8) {
            throw core::FormatError("RenderWare: Sektor ist abgeschnitten");
        }

        sector.positions.reserve(vertexCount);
        for (std::size_t i = 0; i < vertexCount; ++i) {
            sector.positions.push_back(reader.readVec3());
        }
        if (header_.format & kRwNormals) {
            sector.normals.reserve(vertexCount);
            for (std::size_t i = 0; i < vertexCount; ++i) {
                const auto x = reader.read<std::int8_t>();
                const auto y = reader.read<std::int8_t>();
                const auto z = reader.read<std::int8_t>();
                reader.bytes(1);
                sector.normals.push_back(core::Vec3{float(x), float(y), float(z)} * (1.0F / 127.0F));
            }
        }
        if (header_.format & kRwPrelit) {
            sector.prelight.reserve(vertexCount);
            for (std::size_t i = 0; i < vertexCount; ++i) {
                sector.prelight.push_back(reader.read<std::uint32_t>());
            }
        }
        for (std::uint32_t set = 0; set < rwTexCoordSets(header_.format); ++set) {
            for (std::size_t i = 0; i < vertexCount; ++i) {
                const auto u = reader.read<float>();
                const auto v = reader.read<float>();
                if (set == 0) {
                    sector.texCoords.push_back({u, v});
                }
            }
        }

        sector.triangles.reserve(triangleCount);
        for (std::size_t i = 0; i < triangleCount; ++i) {
            const std::size_t material = materialBase + reader.read<std::uint16_t>();
            if (material >= world_.materials.textureNames.size()) {
                throw core::FormatError("RenderWare: Material-Index außerhalb des Bereichs");
            }
            RwTriangle triangle;
            triangle.material = static_cast<std::uint16_t>(material);
            for (auto& index : triangle.indices) {
                index = reader.read<std::uint16_t>();
                if (index >= vertexCount) {
                    throw core::FormatError("RenderWare: Vertex-Index außerhalb des Bereichs");
                }
            }
            sector.triangles.push_back(triangle);
        }
        if (reader.remaining() != 0) {
            throw core::FormatError("RenderWare: Sektorgröße passt nicht zum Format");
        }

        world_.sectors.push_back(std::move(sector));
        return {true, static_cast<std::uint32_t>(world_.sectors.size() - 1)};
    }

    const WorldHeader& header_;
    RwWorld& world_;
    std::pmr::memory_resource* memory_;
};

}  // namespace

RwWorld parseRwWorld(std::span<const std::byte> file, std::pmr::memory_resource* memory) {
    const auto worldChunk = RwChunkReader(file).find(RwChunkType::World);
    if (!worldChunk) {
        throw core::FormatError("RenderWare: Datei enthält keine Welt");
    }
    RwChunkReader chunks(worldChunk->data);
    const auto header = readHeader(chunks.expect(RwChunkType::Struct).data);
    if (header.format & kRwNative) {
        throw core::FormatError("RenderWare: PS2-native Welten werden nicht unterstützt");
    }

    RwWorld world(memory);
    world.materials = readMaterialList(chunks.expect(RwChunkType::MaterialList).data, memory);

    const auto root = chunks.expect(header.rootIsSector ? RwChunkType::AtomicSector
                                                        : RwChunkType::PlaneSector);
    world.root = SectorParser(header, world, memory).parse(root, 0);

    std::size_t vertices = 0;
    std::size_t triangles = 0;
    for (const auto& sector : world.sectors) {
        vertices += sector.positions.size();
        triangles += sector.triangles.size();
    }
    if (world.nodes.size() != header.nodeCount || world.sectors.size() != header.sectorCount ||
        vertices != header.vertexCount || triangles != header.triangleCount) {
        throw core::FormatError("RenderWare: Welt passt nicht zu den Zahlen im Header");
    }
    return world;
}

}  // namespace garfield::formats

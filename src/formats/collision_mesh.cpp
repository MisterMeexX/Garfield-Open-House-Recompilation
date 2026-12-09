#include "formats/collision_mesh.h"

#include "core/byte_reader.h"

namespace garfield::formats {
namespace {

constexpr std::uint64_t kHeaderSize = 8;
constexpr std::uint64_t kVertexSize = 12;
constexpr std::uint64_t kTriangleSize = 52;

}  // namespace

CollisionMesh parseCollisionMesh(std::span<const std::byte> data, std::pmr::memory_resource* memory) {
    core::ByteReader reader(data);
    const std::uint64_t vertexCount = reader.read<std::uint32_t>();
    const std::uint64_t triangleCount = reader.read<std::uint32_t>();
    // Die Größe muss exakt passen; das begrenzt zugleich die Allokation.
    if (kHeaderSize + vertexCount * kVertexSize + triangleCount * kTriangleSize != data.size()) {
        throw core::FormatError("Mesh: Dateigröße passt nicht zum Header");
    }

    CollisionMesh mesh(memory);
    mesh.vertices.reserve(vertexCount);
    for (std::uint64_t i = 0; i < vertexCount; ++i) {
        mesh.vertices.push_back(reader.readVec3());
    }

    mesh.triangles.reserve(triangleCount);
    for (std::uint64_t i = 0; i < triangleCount; ++i) {
        MeshTriangle triangle;
        for (auto& index : triangle.indices) {
            index = reader.read<std::uint16_t>();
            if (index >= vertexCount) {
                throw core::FormatError("Mesh: Vertex-Index außerhalb des Bereichs");
            }
        }
        triangle.id = reader.read<std::uint16_t>();
        triangle.attribute = reader.read<std::uint32_t>();
        triangle.normal = reader.readVec3();
        triangle.center = reader.readVec3();
        triangle.halfExtent = reader.readVec3();
        triangle.flags = reader.read<std::uint32_t>();
        mesh.triangles.push_back(triangle);
    }
    return mesh;
}

}  // namespace garfield::formats

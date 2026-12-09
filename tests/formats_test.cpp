#include <memory_resource>

#include "core/error.h"
#include "fixtures.h"
#include "formats/ape_scene.h"
#include "formats/collision_mesh.h"
#include "formats/pak_archive.h"
#include "formats/rw_clump.h"
#include "formats/rw_texture.h"
#include "formats/rw_world.h"
#include "test_framework.h"

using garfield::core::FormatError;
using garfield::core::Vec3;
using namespace garfield::formats;

TEST_CASE(pak_finds_files_ignoring_case) {
    const auto archive = PakArchive::fromBytes(fixtures::pak({{"dir/a.txt", fixtures::bytesOf("abc")}}));
    CHECK(archive.entries().size() == 1);
    CHECK(archive.file("DIR/A.TXT").size() == 3);
    CHECK_THROWS(archive.file("missing"), FormatError);
}

TEST_CASE(pak_rejects_damaged_input) {
    auto wrongMagic = fixtures::pak({});
    wrongMagic[0] = std::byte{'X'};
    CHECK_THROWS(PakArchive::fromBytes(wrongMagic), FormatError);

    auto truncated = fixtures::pak({{"a", fixtures::bytesOf("abc")}});
    truncated.pop_back();
    CHECK_THROWS(PakArchive::fromBytes(truncated), FormatError);
}

TEST_CASE(mesh_reads_all_fields) {
    std::pmr::monotonic_buffer_resource memory;
    const auto mesh = parseCollisionMesh(fixtures::mesh(), &memory);
    CHECK(mesh.vertices.size() == 3);
    CHECK(mesh.triangles.size() == 1);
    CHECK(mesh.triangles[0].attribute == 7);
    CHECK(mesh.triangles[0].flags == 5);
    CHECK((mesh.triangles[0].center == Vec3{150, 0, 25}));
}

TEST_CASE(mesh_rejects_bad_index_and_size) {
    std::pmr::monotonic_buffer_resource memory;
    CHECK_THROWS(parseCollisionMesh(fixtures::mesh(3), &memory), FormatError);

    auto truncated = fixtures::mesh();
    truncated.pop_back();
    CHECK_THROWS(parseCollisionMesh(truncated, &memory), FormatError);
}

TEST_CASE(rw_world_reads_bsp_geometry_and_materials) {
    std::pmr::monotonic_buffer_resource memory;
    const auto world = parseRwWorld(fixtures::rwWorld(), &memory);
    CHECK(world.nodes.size() == 1);
    CHECK(world.sectors.size() == 2);
    CHECK(!world.root.isSector);
    CHECK(world.nodes[0].left.isSector);
    CHECK_NEAR(world.nodes[0].split, 100.F);
    CHECK(world.materials.textureNames.size() == 1);
    CHECK(world.materials.textureNames[0] == "wall");
    CHECK(world.materials.colors[0] == 0xFFFFFFFF);
    CHECK((world.sectors[1].positions[0] == Vec3{200, 0, 0}));
    CHECK((world.sectors[1].normals[0] == Vec3{1, 0, 0}));
    CHECK((world.sectors[1].boxMax == Vec3{210, 0, 10}));
}

TEST_CASE(rw_world_rejects_damaged_input) {
    std::pmr::monotonic_buffer_resource memory;
    CHECK_THROWS(parseRwWorld(fixtures::rwWorld(3), &memory), FormatError);

    auto truncated = fixtures::rwWorld();
    truncated.pop_back();
    CHECK_THROWS(parseRwWorld(truncated, &memory), FormatError);

    auto wrongVersion = fixtures::rwWorld();
    wrongVersion[8] = std::byte{0};
    CHECK_THROWS(parseRwWorld(wrongVersion, &memory), FormatError);
}

TEST_CASE(rw_clump_reads_frames_geometry_and_corner_order) {
    std::pmr::monotonic_buffer_resource memory;
    const auto clumps = parseRwClumps(fixtures::rwModel(0x4CFFFFFF), &memory);
    CHECK(clumps.size() == 1);

    const auto& clump = clumps[0];
    CHECK(clump.frames.size() == 2);
    CHECK(clump.frames[1].parent == 0);
    CHECK((clump.frames[1].local.position == Vec3{0, 5, 0}));
    CHECK(clump.atomics.size() == 1);
    CHECK(clump.atomics[0].frame == 1);

    const auto& geometry = clump.geometries[0];
    CHECK((geometry.triangles[0].indices == std::array<std::uint16_t, 3>{0, 1, 2}));
    CHECK((geometry.positions[1] == Vec3{10, 0, 0}));
    CHECK(geometry.materials.textureNames[0] == "wood");
    CHECK(geometry.materials.colors[0] == 0x4CFFFFFF);
}

TEST_CASE(rw_clump_rejects_damaged_input) {
    std::pmr::monotonic_buffer_resource memory;
    CHECK_THROWS(parseRwClumps(fixtures::rwModel(0xFFFFFFFF, 3), &memory), FormatError);
    CHECK_THROWS(parseRwClumps(fixtures::rwWorld(), &memory), FormatError);  // kein Clump

    auto truncated = fixtures::rwModel();
    truncated.pop_back();
    CHECK_THROWS(parseRwClumps(truncated, &memory), FormatError);
}

TEST_CASE(ape_parses_blocks_and_ignores_comments) {
    std::pmr::monotonic_buffer_resource memory;
    const auto scene = parseApe(
        "AI_PORTAL\r\n\tPOS\t1.5, -2, 3\r\n\tNAME\t\"P\"\r\n#\tPOS\t9, 9, 9\r\nEND\r\n\r\n"
        "CREATE_AI\t\"P\"\r\n#AI_TV\r\nCHECKPOINT\r\n\tNAME\t\"C\"\r\nEND\r\n",
        &memory);
    CHECK(scene.objects.size() == 2);
    CHECK(scene.objects[0].type == "AI_PORTAL");
    CHECK(scene.objects[0].name() == "P");
    CHECK((scene.objects[0].vec3("POS") == Vec3{1.5F, -2, 3}));
    CHECK(!scene.objects[1].vec3("POS"));

    const auto disabled = parseApe(
        "AI_GENERIC\r\n\tNAME\t\"comchair\"\r\nEND\r\n#CREATE_AI\t\"comchair\"\r\n"
        "AI_GENERIC\r\n\tNAME\t\"real\"\r\nEND\r\nCREATE_AI\t\"real\"\r\n",
        &memory);
    CHECK(disabled.objects.size() == 1);
    CHECK(disabled.objects[0].name() == "real");
}

TEST_CASE(ape_rejects_unfinished_block_and_bad_vector) {
    std::pmr::monotonic_buffer_resource memory;
    CHECK_THROWS(parseApe("AI_KEY\n\tNAME \"k\"\n", &memory), FormatError);

    const auto scene = parseApe("X\n\tSIZE 1, 2\nEND\n", &memory);
    CHECK_THROWS(scene.objects[0].vec3("SIZE"), FormatError);
}

TEST_CASE(rw_textures_resolve_palette_and_padded_rows) {
    std::pmr::monotonic_buffer_resource memory;
    const auto textures = parseRwTextures(fixtures::rwDictionary("wood", 0x40), &memory);
    CHECK(textures.size() == 1);
    CHECK(textures[0].name == "wood");
    CHECK(textures[0].addressU == RwAddressMode::Clamp);
    CHECK(textures[0].addressV == RwAddressMode::Wrap);

    const auto& level = textures[0].levels.at(0);
    CHECK(level.width == 2 && level.height == 2);
    CHECK(level.pixels.size() == 4);
    CHECK(level.pixels[0] == 0xFF0000FF);
    CHECK(level.pixels[1] == 0x4000FF00);
    CHECK(level.pixels[2] == 0x4000FF00);  // zweite Zeile beginnt nach dem Füllbereich
    CHECK(level.pixels[3] == 0xFF0000FF);
}

TEST_CASE(rw_textures_handle_missing_and_damaged_dictionaries) {
    std::pmr::monotonic_buffer_resource memory;
    CHECK(parseRwTextures(fixtures::rwModel(), &memory).empty());
    CHECK_THROWS(parseRwTextures(fixtures::rwDictionary("wood", 255, 4), &memory), FormatError);

    auto truncated = fixtures::rwDictionary("wood");
    truncated.pop_back();
    CHECK_THROWS(parseRwTextures(truncated, &memory), FormatError);
}

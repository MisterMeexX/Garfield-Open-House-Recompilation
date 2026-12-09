#include <memory_resource>
#include <string>

#include "level_fixture.h"
#include "test_framework.h"
#include "world/world.h"

using garfield::core::Transform;
using garfield::core::Vec3;
using namespace garfield::world;

namespace {

using fixtures::makeLevel;

std::string portal(const char* name, int target) {
    return std::string("AI_PORTAL\nNAME \"") + name + "\"\nLEVEL " + std::to_string(target) + "\nEND\n";
}

}  // namespace

TEST_CASE(transform_uses_measured_yaw_direction) {
    const Transform quarter(90.F, {});
    const auto v = quarter.direction({1, 0, 0});
    CHECK_NEAR(v.x, 0.F);
    CHECK_NEAR(v.z, -1.F);
    CHECK_NEAR(quarter.extent({10, 2, 30}).x, 30.F);
    CHECK_NEAR(quarter.extent({10, 2, 30}).z, 10.F);
}

TEST_CASE(root_transform_moves_every_coordinate_source_alike) {
    const auto level = makeLevel(1,
                                 "AI_FURNACEDOOR\nNAME \"f\"\nPOS 100, 0, 0\nROT 0, 15, 0\n"
                                 "SMOKE 200, 0, 0\nSIZE 10, 2, 30\nVEL 1, 0, 0\nEND\n");
    level->setRootTransform(Transform(90.F, {0, 1000, 0}));

    // (100,0,0) wird zu (0,1000,-100) - in Meshes und Objekten gleichermaßen.
    for (const auto kind : {MeshKind::Collision, MeshKind::Camera}) {
        const auto vertex = level->vertex(kind, 0);
        CHECK_NEAR(vertex.x, 0.F);
        CHECK_NEAR(vertex.y, 1000.F);
        CHECK_NEAR(vertex.z, -100.F);

        const auto triangle = level->triangle(kind, 0);
        CHECK_NEAR(triangle.center.x, 25.F);
        CHECK_NEAR(triangle.center.z, -150.F);
        CHECK_NEAR(triangle.halfExtent.x, 25.F);
        CHECK_NEAR(triangle.halfExtent.z, 50.F);
        CHECK_NEAR(triangle.normal.y, -5000.F);
    }

    const auto placement = level->placement(0);
    CHECK_NEAR(placement.position->z, -100.F);
    CHECK_NEAR(placement.position->y, 1000.F);
    CHECK_NEAR(placement.smoke->z, -200.F);
    CHECK_NEAR(placement.size->x, 30.F);
    CHECK_NEAR(placement.velocity->z, -1.F);
    CHECK_NEAR(placement.localRotation->y, 15.F);
    CHECK_NEAR(placement.rootYawDegrees, 90.F);
}

TEST_CASE(root_transform_moves_geometry_and_bsp_together) {
    const auto level = makeLevel(1, "");
    level->setRootTransform(Transform(90.F, {0, 1000, 0}));

    // Sektor 1 beginnt lokal bei (200,0,0), in der Welt also bei (0,1000,-200).
    const auto triangle = level->sectorTriangle(1, 0);
    CHECK_NEAR(triangle.vertices[0].y, 1000.F);
    CHECK_NEAR(triangle.vertices[0].z, -200.F);
    CHECK_NEAR(triangle.normals[0].z, -1.F);
    CHECK(triangle.texture == "wall");
    CHECK_NEAR(level->sectorBox(1).center.z, -205.F);

    // Die lokale Ebene x = 100 ist nach der Drehung die Ebene -z = 100.
    const auto plane = level->bspPlane(0);
    CHECK_NEAR(plane.normal.z, -1.F);
    CHECK_NEAR(plane.split, 100.F);

    CHECK(level->sectorsAt({0, 1000, -200}) == std::vector<std::size_t>{1});
    CHECK(level->sectorsAt({0, 1000, 0}) == std::vector<std::size_t>{0});
}

TEST_CASE(bsp_queries_follow_any_root_transform) {
    const auto level = makeLevel(1, "");
    level->setRootTransform(Transform(37.F, {500, -20, 900}));
    for (std::size_t sector = 0; sector < level->sectorCount(); ++sector) {
        for (const auto& vertex : level->sectorTriangle(sector, 0).vertices) {
            CHECK(level->sectorsAt(vertex, 0.01F) == std::vector<std::size_t>{sector});
        }
    }
}

TEST_CASE(special_cases_of_rot_and_size) {
    const auto level = makeLevel(1,
                                 "AI_PICTURE\nPOS 1, 2, 3\nROT -40\nEND\n"
                                 "AI_PARTICLE\nSIZE 20, 20\nEMIT_SIZE 200, 100, 200\nEND\n");
    const auto picture = level->placement(0);
    CHECK_NEAR(*picture.pictureRotation, -40.F);
    CHECK(!picture.localRotation);

    const auto particle = level->placement(1);
    CHECK(!particle.size);
    CHECK(particle.emitSize.has_value());
}

TEST_CASE(resetting_the_root_restores_source_coordinates) {
    const auto level = makeLevel(1, "");
    level->setRootTransform(Transform(37.F, {5, 6, 7}));
    level->setRootTransform(Transform{});
    CHECK((level->vertex(MeshKind::Collision, 0) == Vec3{100, 0, 0}));
}

TEST_CASE(portals_are_paired_by_name_and_target) {
    World world;
    world.add(makeLevel(3, portal("A", 4) + portal("lonely", 4)));
    world.add(makeLevel(4, portal("A", 3)));

    const auto report = world.portals();
    CHECK(report.links.size() == 1);
    CHECK(report.links[0].levelA == 3);
    CHECK(report.links[0].levelB == 4);
    CHECK(report.unmatched.size() == 1);
    CHECK(report.unmatched[0] == "lonely");
}

TEST_CASE(euler_frame_turns_like_the_root_transform) {
    const auto frame = garfield::core::eulerFrame({0, 30, 0}, {});
    const auto expected = Transform(30.F, {}).direction({1, 2, 3});
    const auto actual = frame.point({1, 2, 3});
    CHECK_NEAR(actual.x, expected.x);
    CHECK_NEAR(actual.y, expected.y);
    CHECK_NEAR(actual.z, expected.z);

    // Erst um X (z -> -y), dann um Y.
    const auto both = garfield::core::eulerFrame({90, 90, 0}, {}).point({0, 0, 1});
    CHECK_NEAR(both.y, -1.F);
    CHECK_NEAR(both.x, 0.F);
}

TEST_CASE(models_are_searched_from_the_ape_folder_upwards) {
    const auto archive = garfield::formats::PakArchive::fromBytes(fixtures::pak({{"room/sub/near.rws", {}},
                                                                                 {"room/mid.rws", {}},
                                                                                 {"far.rws", {}},
                                                                                 {"ai2/door.rws", {}},
                                                                                 {"collect/jigsaw.rws", {}}}));
    const auto collect =
        CollectTable::parse("COLLECT_DEF\n\tNAME \"Trumpet\"\n\tMESH \"far\"\n\tSPEECH1 3 # x\nEND\n");

    std::pmr::monotonic_buffer_resource memory;
    const auto resolve = [&](const char* ape) {
        const auto scene = garfield::formats::parseApe(ape, &memory);
        return resolveModels(scene.objects.at(0), "room/sub/objects.ape", archive, collect);
    };
    const auto first = [&](const char* ape) { return resolve(ape).models.at(0).file; };

    CHECK(first("AI_GENERIC\nMESH \"NEAR\"\nEND\n") == "room/sub/NEAR.rws");
    CHECK(first("AI_GENERIC\nMESH \"mid.RWS\"\nEND\n") == "room/mid.rws");
    CHECK(first("AI_GENERIC\nMESH \"far\"\nEND\n") == "far.rws");
    CHECK(first("AI_DOOR\nMESH \"door\"\nEND\n") == "ai2/door.rws");
    CHECK(first("COLLECTABLE\nNAME \"trumpet\"\nEND\n") == "far.rws");
    CHECK(first("AI_JIGSAWPIECE\nEND\n") == "collect/jigsaw.rws");

    CHECK(first("AI_LOCKEDDOOR\nMESH \"Nowhere/door\"\nEND\n") == "ai2/door.rws");
    CHECK(resolve("AI_LOCKEDDOOR\nMESH \"AI3/gone\"\nEND\n").missing.size() == 1);
    CHECK(resolve("AI_GENERIC\nMESH \"gone\"\nEND\n").missing.size() == 1);
    CHECK(resolve("COLLECTABLE\nNAME \"unknown\"\nEND\n").missing.size() == 1);
    const auto portalModels = resolve("AI_PORTAL\nEND\n");
    CHECK(portalModels.models.empty() && portalModels.missing.empty());
    const auto empty = resolve("AI_GENERIC\nMESH \"\"\nEND\n");
    CHECK(empty.models.empty() && empty.missing.empty());
}

TEST_CASE(models_use_object_placement_and_root_transform) {
    const auto level = makeLevel(1, "AI_GENERIC\nMESH \"m\"\nPOS 100, 0, 0\nROT 0, 90, 0\nEND\n",
                                 {{"m.rws", fixtures::rwModel()}});
    CHECK(level->instanceCount() == 1);
    CHECK(level->instance(0).object == 0);

    // Ecke (10,0,0): Frame +5 in y, Drehung 90 Grad -> (0,5,-10), dann POS. Der Wurzel-Frame zählt nicht.
    auto corner = level->instanceTriangles(0).at(0).vertices[1];
    CHECK_NEAR(corner.x, 100.F);
    CHECK_NEAR(corner.y, 5.F);
    CHECK_NEAR(corner.z, -10.F);

    level->setRootTransform(Transform(90.F, {0, 1000, 0}));
    corner = level->instanceTriangles(0).at(0).vertices[1];
    CHECK_NEAR(corner.x, -10.F);
    CHECK_NEAR(corner.y, 1005.F);
    CHECK_NEAR(corner.z, -100.F);
}

TEST_CASE(chest_lid_sits_on_the_rear_top_edge) {
    const auto level = makeLevel(1, "AI_CHEST\nPOS 0, 0, 0\nEND\n",
                                 {{"chest/chbase.rws", fixtures::rwModel()},
                                  {"chest/chlid.rws", fixtures::rwModel()}});
    CHECK(level->instanceCount() == 2);
    // Das Unterteil reicht von y = 5 bis 15 bei z = 0, der Deckel beginnt also bei 15 + 5.
    CHECK_NEAR(level->instanceTriangles(1).at(0).vertices[0].y, 20.F);
}

TEST_CASE(level_binds_textures_and_keeps_identical_ones_once) {
    const auto ape = "AI_GENERIC\nMESH \"a\"\nPOS 0, 0, 0\nEND\nAI_GENERIC\nMESH \"b\"\nPOS 0, 0, 0\nEND\n"
                     "AI_GENERIC\nMESH \"c\"\nPOS 0, 0, 0\nEND\n";
    const auto level = makeLevel(1, ape,
                                 {{"a.rws", fixtures::join({fixtures::rwDictionary("WOOD"), fixtures::rwModel()})},
                                  {"b.rws", fixtures::join({fixtures::rwDictionary("wood"), fixtures::rwModel()})},
                                  {"c.rws", fixtures::rwModel()}});  // ohne eigenes Wörterbuch
    CHECK(level->textureCount() == 1);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(level->instanceTriangles(i).at(0).textureIndex == 0);
    }
    CHECK(level->sectorTriangle(0, 0).textureIndex == kNoTexture);  // "wall" gibt es nicht
}

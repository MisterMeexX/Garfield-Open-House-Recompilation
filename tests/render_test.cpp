#include "core/math.h"
#include "level_fixture.h"
#include "render/fly_camera.h"
#include "render/scene_builder.h"
#include "test_framework.h"

using garfield::core::Transform;
using garfield::render::buildLevelGeometry;
using garfield::render::FlyCamera;

TEST_CASE(camera_axes_follow_the_right_handed_system) {
    FlyCamera camera;
    CHECK_NEAR(camera.forward().z, 1.F);
    CHECK_NEAR(camera.right().x, -1.F);

    camera.rotate(90.F, 0.F);
    CHECK_NEAR(camera.forward().x, 1.F);
    CHECK_NEAR(camera.right().z, 1.F);

    camera.rotate(0.F, 500.F);
    CHECK_NEAR(camera.pitchDegrees(), 89.F);

    FlyCamera moving;
    moving.move(10.F, 2.F, 5.F);
    CHECK_NEAR(moving.position.z, 10.F);
    CHECK_NEAR(moving.position.x, -2.F);
    CHECK_NEAR(moving.position.y, 5.F);
}

TEST_CASE(scene_builder_uses_world_space_for_every_list) {
    const auto level = fixtures::makeLevel(1,
                                           "AI_PORTAL\nNAME \"p\"\nLEVEL 2\nPOS 100, 0, 0\nSIZE 0, 0, 0\nEND\n"
                                           "CHECKPOINT\nNAME \"c\"\nPOS 1, 1, 1\nEND\n");
    level->setRootTransform(Transform(0.F, {0, 1000, 0}));
    const auto geometry = buildLevelGeometry(*level);

    CHECK(geometry.world.vertices.size() == 6);   // zwei Dreiecke
    CHECK(geometry.collisionLines.size() == 6);   // ein Dreieck, drei Kanten
    CHECK(geometry.cameraLines.size() == 6);
    CHECK(geometry.markerLines.size() == 24);     // nur das Portal, kein CHECKPOINT
    CHECK_NEAR(geometry.world.vertices[0].position.y, 1000.F);
    CHECK_NEAR(geometry.collisionLines[0].position.y, 1000.F);
    CHECK_NEAR(geometry.markerLines[0].position.y, 1000.F - 180.F);
    CHECK_NEAR(geometry.houseBounds.min.y, 1000.F);
    CHECK_NEAR(geometry.houseBounds.max.x, 200.F);
}

TEST_CASE(scene_builder_separates_translucent_models_and_drops_their_marker) {
    const auto level = fixtures::makeLevel(1,
                                           "AI_GENERIC\nMESH \"solid\"\nPOS 0, 0, 0\nEND\n"
                                           "AI_GENERIC\nMESH \"glow\"\nPOS 0, 0, 0\nEND\n"
                                           "AI_GENERIC\nMESH \"gone\"\nPOS 0, 0, 0\nEND\n",
                                           {{"solid.rws", fixtures::rwModel()},
                                            {"glow.rws", fixtures::rwModel(0x4CFFFFFF)}});
    const auto geometry = buildLevelGeometry(*level);

    CHECK(geometry.models.vertices.size() == 3);
    CHECK(geometry.modelsTranslucent.vertices.size() == 3);
    CHECK((geometry.modelsTranslucent.vertices[0].color >> 24) == 0x4C);
    CHECK(geometry.markerLines.size() == 24);  // nur das Objekt ohne Modell
    CHECK(level->missingModels().size() == 1);
}

TEST_CASE(scene_builder_keeps_door_models_apart) {
    const auto level = fixtures::makeLevel(1,
                                           "AI_GENERIC\nMESH \"solid\"\nPOS 0, 0, 0\nEND\n"
                                           "AI_LOCKEDDOOR\nMESH \"solid\"\nPOS 0, 0, 0\nEND\n",
                                           {{"solid.rws", fixtures::rwModel()}});
    level->setRootTransform(Transform(0.F, {0, 1000, 0}));
    const auto geometry = buildLevelGeometry(*level);

    CHECK(geometry.models.vertices.size() == 3);
    CHECK(geometry.doors.size() == 1);
    CHECK(geometry.doors[0].opaque.vertices.size() == 3);
    CHECK(geometry.doors[0].translucent.vertices.empty());
    CHECK_NEAR(geometry.doors[0].hinge.y, 1000.F);
    CHECK_NEAR(geometry.doors[0].opaque.vertices[0].position.y, geometry.models.vertices[0].position.y);
}

TEST_CASE(scene_builder_keeps_pickups_apart) {
    const auto level = fixtures::makeLevel(1, "AI_KEY\nNAME \"k\"\nPOS 0, 0, 0\nEND\n",
                                           {{"collect/jskey01.rws", fixtures::rwModel()}});
    level->setRootTransform(Transform(0.F, {0, 1000, 0}));
    const auto geometry = buildLevelGeometry(*level);

    CHECK(geometry.models.vertices.empty());
    CHECK(geometry.pickups.size() == 1);
    CHECK(geometry.pickups[0].opaque.vertices.size() == 3);
    CHECK_NEAR(geometry.pickups[0].opaque.vertices[0].position.y, 1005.F);
}

TEST_CASE(scene_builder_batches_by_texture_and_blends_soft_alpha) {
    const auto ape = "AI_GENERIC\nMESH \"hard\"\nPOS 0, 0, 0\nEND\nAI_GENERIC\nMESH \"soft\"\nPOS 0, 0, 0\nEND\n";
    const auto level = fixtures::makeLevel(
        1, ape,
        {{"hard.rws", fixtures::join({fixtures::rwDictionary("wood", 0), fixtures::rwModel(0xFF808080)})},
         {"soft.rws", fixtures::join({fixtures::rwDictionary("glass", 0x40), fixtures::rwModel()})}});
    // Das zweite Modell heißt im Material ebenfalls "wood" und findet deshalb die erste Textur.
    const auto geometry = buildLevelGeometry(*level);

    CHECK(geometry.textures.size() == 2);
    CHECK(!garfield::render::hasSoftAlpha(*geometry.textures[0]));
    CHECK(garfield::render::hasSoftAlpha(*geometry.textures[1]));

    CHECK(geometry.models.vertices.size() == 6);
    CHECK(geometry.models.batches.size() == 1);
    CHECK(geometry.models.batches[0].texture == 0);
    CHECK(geometry.models.batches[0].count == 6);
    CHECK((geometry.models.vertices[0].color == 0xFF808080));  // Licht weiß mal Materialgrau

    CHECK(geometry.world.batches.size() == 1);
    CHECK(geometry.world.batches[0].texture == garfield::world::kNoTexture);
}

TEST_CASE(scene_builder_adds_floor_underside_ceilings_for_house_levels) {
    fixtures::Bytes header;
    fixtures::put<std::uint32_t>(header, 1);  // Wurzel ist ein Atomic-Sektor
    for (int i = 0; i < 3; ++i) {
        fixtures::put(header, 0.F);
    }
    for (const std::uint32_t v : {1U, 3U, 0U, 1U, 0U, 0x10U}) {
        fixtures::put(header, v);
    }
    fixtures::Bytes matIdx;
    fixtures::put<std::uint32_t>(matIdx, 1);
    fixtures::put<std::int32_t>(matIdx, -1);
    const auto materials = fixtures::chunk(0x08, fixtures::join({fixtures::chunk(0x01, matIdx), fixtures::rwMaterial("floor")}));
    fixtures::Bytes sec;
    for (const std::uint32_t v : {0U, 1U, 3U}) {
        fixtures::put(sec, v);
    }
    for (const float v : {0.F, 0.F, 0.F, 10.F, 0.F, 10.F}) {
        fixtures::put(sec, v);
    }
    fixtures::put<std::uint64_t>(sec, 0);
    for (const float v : {0.F, 0.F, 0.F, 0.F, 0.F, 10.F, 10.F, 0.F, 0.F}) {
        fixtures::put(sec, v);
    }
    for (int i = 0; i < 3; ++i) {
        fixtures::put<std::uint32_t>(sec, 0x00007F00);
    }
    for (const std::uint16_t v : {std::uint16_t{0}, std::uint16_t{0}, std::uint16_t{1}, std::uint16_t{2}}) {
        fixtures::put(sec, v);
    }
    const auto worldBytes = fixtures::chunk(
        0x0B, fixtures::join({fixtures::chunk(0x01, header), materials, fixtures::chunk(0x09, fixtures::chunk(0x01, sec))}));
    const auto pak = garfield::formats::PakArchive::fromBytes(
        fixtures::pak({{"w.rws", worldBytes}, {"c.bin", fixtures::mesh()}, {"s.ape", {}}}));
    const std::array<std::string_view, 1> ape{"s.ape"};
    const garfield::world::LevelDescriptor desc{2, "basement", "B.PAK", "w.rws", "c.bin", "c.bin", ape};
    const auto level = garfield::world::Level::load(desc, pak, {});
    const auto geometry = buildLevelGeometry(*level);
    CHECK(geometry.world.vertices.size() == 6);
    bool hasUnderside = false;
    for (const auto& v : geometry.world.vertices) {
        if (std::abs(v.position.y - (-2.0F)) < 0.01F) {
            hasUnderside = true;
        }
    }
    CHECK(hasUnderside);
}

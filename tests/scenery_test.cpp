#include <array>
#include <vector>

#include "level_fixture.h"
#include "render/scene_builder.h"
#include "test_framework.h"
#include "world/scenery.h"

using garfield::core::Transform;
using garfield::core::Vec3;
using namespace garfield::world;

namespace {

using Triangle = std::array<Vec3, 3>;

// Senkrechtes Rechteck in der Ebene x = `x`.
void quad(std::vector<Triangle>& out, float x, float z0, float z1, float y0, float y1) {
    out.push_back({Vec3{x, y0, z0}, Vec3{x, y0, z1}, Vec3{x, y1, z1}});
    out.push_back({Vec3{x, y0, z0}, Vec3{x, y1, z1}, Vec3{x, y1, z0}});
}

// Der Sektor bei x = 0 liegt über dem Boden, der bei x = 200 nicht mehr.
std::unique_ptr<Level> sampleLevel(int id, const char* texture) {
    const std::vector<Triangle> floor{{Vec3{-50, 0, -50}, Vec3{-50, 0, 50}, Vec3{50, 0, 50}},
                                      {Vec3{-50, 0, -50}, Vec3{50, 0, 50}, Vec3{50, 0, -50}}};
    return fixtures::makeLevel(id, "",
                               {{"w.rws", fixtures::rwWorld(2, texture)}, {"c.bin", fixtures::collisionMesh(floor)}});
}

}  // namespace

TEST_CASE(static_door_is_the_face_of_door_size_with_its_knob) {
    const DoorCopy door{"d", 1, 0, {0, 0, -900}, {0, 0, 900}, 0.F, 2000.F, 90.F};
    std::vector<Triangle> triangles;
    quad(triangles, 250, -900, 900, 0, 2000);    // 0, 1: feste Tür
    quad(triangles, 300, 600, 700, 900, 1000);   // 2, 3: Knauf darauf
    quad(triangles, 250, -900, -700, 0, 2000);   // 4, 5: Rahmen, zu schmal
    quad(triangles, 2000, -900, 900, 0, 2000);   // 6, 7: zu weit weg
    quad(triangles, 700, -100, 100, 900, 1000);  // 8, 9: hat nichts mit der Tür zu tun

    CHECK((findStaticDoor(triangles, door) == std::vector<std::size_t>{0, 1, 2, 3}));

    const std::vector<Triangle> loose(triangles.begin() + 2, triangles.end());
    CHECK(findStaticDoor(loose, door).empty());  // ohne Türfläche bleibt auch der Rest
}

TEST_CASE(plain_faces_outside_the_floor_are_backdrops_of_the_garden) {
    const auto level = sampleLevel(kGroundFloorLevel, "JSblank");
    level->setRootTransform(Transform(90.F, {0, 1000, 0}));
    CHECK((findStandIns(*level, {}) == std::vector<int>{0, kGardenLevel}));

    const auto geometry = garfield::render::buildLevelGeometry(*level);
    CHECK(geometry.level == 3);
    CHECK(geometry.world.vertices.size() == 3);
    CHECK(geometry.standIns.size() == 1);
    CHECK(geometry.standIns[0].hiddenBy == kGardenLevel);
    CHECK(geometry.standIns[0].opaque.vertices.size() == 3);
}

TEST_CASE(each_main_floor_replaces_the_copy_the_other_one_carries) {
    // Die Testwelt liegt in Höhe 0, also unter dem Boden des 1. Stocks.
    const auto first = sampleLevel(kFirstFloorLevel, "wall");
    const int below = kGroundFloorLevel;
    CHECK((findStandIns(*first, {}) == std::vector<int>{below, below}));
    first->setRootTransform(Transform(0.F, {0, 5000, 0}));  // die Grenze wandert mit
    CHECK((findStandIns(*first, {}) == std::vector<int>{below, below}));

    const auto ground = sampleLevel(kGroundFloorLevel, "wall");
    CHECK((findStandIns(*ground, {}) == std::vector<int>{0, 0}));
}

TEST_CASE(textured_faces_and_the_garden_have_no_backdrops) {
    CHECK((findStandIns(*sampleLevel(14, "wall"), {}) == std::vector<int>{0, 0}));
    CHECK((findStandIns(*sampleLevel(kGardenLevel, ""), {}) == std::vector<int>{0, 0}));
}

#include <array>
#include <cmath>
#include <vector>

#include "level_fixture.h"
#include "test_framework.h"
#include "world/balls.h"
#include "world/explorer.h"

using garfield::core::Transform;
using garfield::core::Vec3;
using namespace garfield::world;

namespace {

constexpr int kRoom = 1;

fixtures::Bytes floorMesh() {
    const std::vector<std::array<Vec3, 3>> triangles{
        {Vec3{-40000, 0, -40000}, Vec3{-40000, 0, 40000}, Vec3{40000, 0, 40000}},
        {Vec3{-40000, 0, -40000}, Vec3{40000, 0, 40000}, Vec3{40000, 0, -40000}}};
    return fixtures::collisionMesh(triangles);
}

World room(const std::string& ape, const Transform& root = {}) {
    World result;
    result.add(fixtures::makeLevel(kRoom, ape, {{"c.bin", floorMesh()}, {"m.rws", fixtures::rwModel(0xFFFFFFFF, 2, 400.0F)}}, {}));
    if (root.yawDegrees() != 0.0F || root.translation().x != 0.0F) {
        result.find(kRoom)->setRootTransform(root);
    }
    return result;
}

const std::string kBall = "AI_BALL\nNAME \"Ball01\"\nMESH \"m\"\nPOS 2000, 400, 0\nMASS 50\nEND\n";

}  // namespace

TEST_CASE(balls_are_found_and_follow_the_root_transform) {
    auto plain = room(kBall);
    auto turned = room(kBall, Transform(90.0F, {0, 100, 0}));
    const auto before = findBalls(*plain.find(kRoom));
    const auto after = findBalls(*turned.find(kRoom));
    CHECK(before.size() == 1 && after.size() == 1);
    CHECK_NEAR(after[0].mass, 50.0F);
    CHECK_NEAR(after[0].center.z, -before[0].center.x);  // +x wird zu -z
    CHECK_NEAR(after[0].center.y, before[0].center.y + 100.0F);
    CHECK(after[0].radius > 0.0F);
}

TEST_CASE(a_ball_rests_on_the_floor_and_rolls_away_when_walked_into) {
    auto world = room(kBall);
    Explorer explorer(world);
    CHECK(explorer.balls().copies().size() == 1);
    const Vec3 rest = explorer.balls().center(0);
    for (int i = 0; i < 120; ++i) {
        explorer.update({}, false, 1.0F / 60.0F);
    }
    CHECK(std::abs(explorer.balls().center(0).x - rest.x) < 5.0F);  // bleibt liegen
    CHECK(explorer.place(kRoom, {1000, 500, 0}));
    for (int i = 0; i < 90; ++i) {
        explorer.update({3000, 0, 0}, false, 1.0F / 60.0F);
    }
    CHECK(explorer.balls().center(0).x > rest.x + 200.0F);  // angestoßen
    for (int i = 0; i < 600; ++i) {
        explorer.update({}, false, 1.0F / 60.0F);
    }
    const Vec3 end = explorer.balls().center(0);
    CHECK(end.y < rest.y + 50.0F && end.y > 0.0F);  // wieder am Boden
}

TEST_CASE(chest_lid_opens_and_closes_when_used_from_the_front) {
    const std::string ape = "AI_CHEST\nNAME \"chest\"\nPOS 3000, 0, 0\nROT 0, 270, 0\nEND\n";
    World world;
    world.add(fixtures::makeLevel(kRoom, ape,
                                  {{"c.bin", floorMesh()},
                                   {"chest/chbase.rws", fixtures::rwModel(0xFFFFFFFF, 2, 300.0F)},
                                   {"chest/chlid.rws", fixtures::rwModel(0xFFFFFFFF, 2, 300.0F)}},
                                  {}));
    const auto decor = findDecor(*world.find(kRoom));
    CHECK(decor.size() == 1);
    CHECK(decor[0].kind == DecorKind::ChestLid);
    CHECK_NEAR(std::sqrt(garfield::core::dot(decor[0].axis, decor[0].axis)), 1.0F);
    CHECK_NEAR(decor[0].axis.y, 0.0F);               // das Scharnier liegt waagerecht
    CHECK(std::abs(decor[0].openDegrees) > 90.0F);
    Explorer explorer(world);
    CHECK(explorer.place(kRoom, {2300, 500, 0}));
    CHECK(!explorer.useChest({-1, 0, 0}));  // abgewandt
    CHECK(explorer.useChest({1, 0, 0}));
    for (int i = 0; i < 90; ++i) {
        explorer.update({}, false, 1.0F / 60.0F);
    }
    CHECK_NEAR(explorer.lidOpenness(0), 1.0F);
    CHECK_NEAR(explorer.decorAngles(kRoom, 0.0F)[0], decor[0].openDegrees);
    CHECK(explorer.useChest({1, 0, 0}));
    for (int i = 0; i < 90; ++i) {
        explorer.update({}, false, 1.0F / 60.0F);
    }
    CHECK_NEAR(explorer.lidOpenness(0), 0.0F);
}
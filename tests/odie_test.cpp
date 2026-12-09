#include <array>
#include <cmath>
#include <vector>

#include "level_fixture.h"
#include "test_framework.h"
#include "world/explorer.h"
#include "world/odie.h"
#include "world/script_objects.h"

using garfield::core::Transform;
using garfield::core::Vec3;
using namespace garfield::world;

namespace {

constexpr float kStep = 1.0F / 60.0F;
constexpr int kRoom = 3;  // Erdgeschoss: dort gibt es einen Odie

fixtures::Bytes floorMesh() {
    const std::vector<std::array<Vec3, 3>> triangles{
        {Vec3{-40000, 0, -40000}, Vec3{-40000, 0, 40000}, Vec3{40000, 0, 40000}},
        {Vec3{-40000, 0, -40000}, Vec3{40000, 0, 40000}, Vec3{40000, 0, -40000}}};
    return fixtures::collisionMesh(triangles);
}

World room(const std::string& ape, const Transform& root = {}, std::optional<Vec3> odie = Vec3{1000, 300, 0}) {
    World result;
    result.add(fixtures::makeLevel(kRoom, ape, {{"c.bin", floorMesh()}, {"m.rws", fixtures::rwModel()}}, {}, odie));
    if (root.yawDegrees() != 0.0F || root.translation().x != 0.0F) {
        result.find(kRoom)->setRootTransform(root);
    }
    return result;
}

float distanceBetween(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

}  // namespace

TEST_CASE(odies_start_follows_the_rooms_root_transform) {
    const Transform root(90.0F, {5000, 0, 0});
    auto world = room("", root);
    const auto start = world.find(kRoom)->odieStart();
    CHECK(start.has_value());
    CHECK_NEAR(start->x, root.point({1000, 300, 0}).x);
    CHECK_NEAR(start->z, root.point({1000, 300, 0}).z);
    const auto creatures = findCreatures(*world.find(kRoom));
    CHECK(creatures.size() == 1);
    CHECK(creatures[0].kind == CreatureKind::Odie);
    CHECK_NEAR(creatures[0].position.x, start->x);
    CHECK(!room("", {}, std::nullopt).find(kRoom)->odieStart());
    // Der Explorer stellt ihn auf den Boden darunter.
    const Explorer explorer(world);
    CHECK(explorer.odies().size() == 1);
    CHECK_NEAR(explorer.odies()[0].walker.feet.y, 0.0F);
}

TEST_CASE(odie_follows_the_figure_and_bumps_into_her) {
    auto world = room("");
    Explorer explorer(world);
    CHECK(explorer.place(kRoom, {9000, 500, 0}));
    bool bumped = false;
    for (int i = 0; i < 60 * 30 && !bumped; ++i) {
        explorer.update({}, false, kStep);
        for (const auto event : explorer.takeOdieEvents()) {
            bumped = bumped || event == OdieEvent::Bumped;
        }
    }
    CHECK(bumped);
    CHECK(distanceBetween(explorer.odies()[0].creature.position, explorer.walker().feet) < 1500.0F);
}

TEST_CASE(odie_tamed_follows_without_bumping) {
    auto world = room("");
    Explorer explorer(world);
    explorer.setOdieTamed(true);
    CHECK(explorer.place(kRoom, {9000, 500, 0}));
    bool bumped = false;
    for (int i = 0; i < 60 * 30; ++i) {
        explorer.update({}, false, kStep);
        for (const auto event : explorer.takeOdieEvents()) {
            bumped = bumped || event == OdieEvent::Bumped;
        }
    }
    CHECK(!bumped);
    CHECK(distanceBetween(explorer.odies()[0].creature.position, explorer.walker().feet) < 1500.0F);
}

TEST_CASE(odie_stands_still_while_the_figure_is_elsewhere) {
    auto world = room("");
    Explorer explorer(world);
    // Die Figur in einem Level ohne Odie: hier gibt es nur dieses eine, also weit weg stellen geht nicht;
    // stattdessen zählt, dass ein Odie ohne Figur im Level liegen bleibt.
    Odie odie = explorer.odies()[0];
    const auto before = odie.creature.position;
    const auto collision = CollisionWorld::fromLevel(*world.find(kRoom));
    for (int i = 0; i < 100; ++i) {
        CHECK(!updateOdie(odie, collision, nullptr, {}, 0.1F));
    }
    CHECK_NEAR(odie.creature.position.x, before.x);
    CHECK_NEAR(odie.creature.position.z, before.z);
}

TEST_CASE(a_kick_sends_odie_away_and_only_from_the_front) {
    auto world = room("");
    const auto collision = CollisionWorld::fromLevel(*world.find(kRoom));
    Odie odie;
    CHECK(placeOdie(odie, collision, {600, 100, 0}, 7));
    CHECK(!kickOdie(odie, {0, 0, 0}, {-1, 0, 0}));  // er steht hinter der Figur
    CHECK(!kickOdie(odie, {-5000, 0, 0}, {1, 0, 0}));  // zu weit weg
    CHECK(kickOdie(odie, {0, 0, 0}, {1, 0, 0}));
    CHECK(odie.state == OdieState::Kicked);
    CHECK(!kickOdie(odie, {0, 0, 0}, {1, 0, 0}));  // nicht noch einmal im Flug
    const Vec3 player{0, 0, 0};
    updateOdie(odie, collision, &player, {}, 0.6F);
    // Zwei Einheiten je Millisekunde, 30 Bilder zu 20 ms: 1200 weit.
    CHECK(odie.creature.position.x > 600.0F + 1000.0F);
    CHECK(odie.state == OdieState::Idle);
    CHECK(odie.cooldown > 400);
}

TEST_CASE(nermal_appears_when_the_parcel_is_picked_up) {
    const char* ape = "AI_GENERIC\nNAME \"FGmail\"\nCLASSNAME \"AI_MAILBOX\"\nPOS -6400, 0, -5000\nEND\n"
                      "COLLECTABLE\nPOS -6000, 0, -4000\nNAME \"FGnermal\"\nEND\n";
    World world;
    world.add(fixtures::makeLevel(kGardenLevel, ape,
                                  {{"c.bin", floorMesh()}, {"m.rws", fixtures::rwModel()}},
                                  CollectTable::parse("COLLECT_DEF\nNAME \"FGnermal\"\nMESH \"m\"\nEND\n")));
    Explorer explorer(world);
    const auto nermal = std::ranges::find_if(explorer.creatures(),
                                             [](const Creature& c) { return c.kind == CreatureKind::Nermal; });
    CHECK(nermal != explorer.creatures().end());
    CHECK(!explorer.present(*nermal));
    CHECK(explorer.place(kGardenLevel, {-5000, 500, -5000}));
    CHECK(explorer.talk() == Talk::Nobody);
    CHECK(explorer.place(kGardenLevel, {-6000, 500, -4000}));
    explorer.update({}, false, kStep);
    CHECK(!explorer.present(*nermal));
    explorer.vacuum({1, 0, 0}, true, 0.5F);
    CHECK(explorer.present(*nermal));
    // Das Päckchen zählt nicht als Ding, das die Figur trägt.
    CHECK(explorer.carriedCount() == 0);
    CHECK(explorer.place(kGardenLevel, {-5000, 500, -5000}));
}
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "core/error.h"
#include "formats/rw_spline.h"
#include "level_fixture.h"
#include "test_framework.h"
#include "world/arlene.h"
#include "world/explorer.h"
#include "world/race.h"
#include "world/script_objects.h"

using garfield::core::Transform;
using garfield::core::Vec3;
using namespace garfield::world;

namespace {

constexpr float kStep = 1.0F / 60.0F;

// Quadratische Strecke mit weit auseinanderliegenden Stützpunkten.
std::vector<Vec3> track() {
    return {{0, 0, 0},         {10000, 0, 0},     {20000, 0, 0},     {20000, 0, 10000},
            {20000, 0, 20000}, {10000, 0, 20000}, {0, 0, 20000},     {0, 0, 10000}};
}

fixtures::Bytes splineFile(const std::vector<Vec3>& points) {
    fixtures::Bytes content(32);
    fixtures::put(content, static_cast<std::uint32_t>(points.size()));
    fixtures::put(content, std::uint32_t{2});
    for (const auto& p : points) {
        fixtures::put(content, p.x);
        fixtures::put(content, p.y);
        fixtures::put(content, p.z);
    }
    return fixtures::chunk(0x0C, content);
}

// Großer Boden bei y = 0.
fixtures::Bytes ground() {
    const std::vector<std::array<Vec3, 3>> triangles{
        {Vec3{-40000, 0, -40000}, Vec3{-40000, 0, 40000}, Vec3{40000, 0, 40000}},
        {Vec3{-40000, 0, -40000}, Vec3{40000, 0, 40000}, Vec3{40000, 0, -40000}}};
    return fixtures::collisionMesh(triangles);
}

std::string flower(const char* name, int type, int x) {
    return std::string("AI_ARLENEFLOWER\nNAME \"") + name + "\"\nTYPE " + std::to_string(type) + "\nPOS " +
           std::to_string(x) + ", 0, 0\nEND\n";
}

CollectTable ingredients() {
    return CollectTable::parse("COLLECT_DEF\nNAME \"KIsauce\"\nMESH \"m\"\nEND\n"
                               "COLLECT_DEF\nNAME \"KIpasta\"\nMESH \"m\"\nEND\n"
                               "COLLECT_DEF\nNAME \"FGnermal\"\nMESH \"m\"\nEND\n");
}

World garden(const std::string& ape, const Transform& root = {}) {
    World world;
    world.add(fixtures::makeLevel(kGardenLevel, ape,
                                  {{"c.bin", ground()},
                                   {"m.rws", fixtures::rwModel()},
                                   {"garden/fgdaff01.rws", fixtures::rwModel()},
                                   {"garden/fgrose01.rws", fixtures::rwModel()},
                                   {"garden/fgorch01.rws", fixtures::rwModel()},
                                   {"ai/nermrace.rws", splineFile(track())}},
                                  ingredients()));
    if (root.yawDegrees() != 0.0F || root.translation().x != 0.0F) {
        world.find(kGardenLevel)->setRootTransform(root);
    }
    return world;
}

std::size_t pickupNamed(const Explorer& explorer, std::string_view name) {
    for (std::size_t i = 0; i < explorer.pickups().size(); ++i) {
        if (explorer.pickups()[i].name == name) {
            return i;
        }
    }
    return explorer.pickups().size();
}

// Läuft die Figur ohne Hindernisse zu `target`.
void walkTo(Explorer& explorer, Vec3 target) {
    for (int frame = 0; frame < 4000; ++frame) {
        const Vec3 offset = target - explorer.walker().feet;
        const float distance = std::hypot(offset.x, offset.z);
        if (distance < 60.0F) {
            return;
        }
        const float speed = std::min(6000.0F, distance / kStep);
        explorer.update({offset.x / distance * speed, 0.0F, offset.z / distance * speed}, false, kStep);
    }
}

}  // namespace

TEST_CASE(spline_file_gives_its_control_points) {
    const auto spline = garfield::formats::parseRwSpline(splineFile(track()));
    CHECK(spline.closed);
    CHECK(spline.points.size() == 8);
    CHECK_NEAR(spline.points[3].z, 10000.0F);
    CHECK_THROWS(garfield::formats::parseRwSpline(fixtures::chunk(0x01, {})), garfield::core::FormatError);
}

TEST_CASE(spline_is_closed_and_smooth) {
    const auto points = track();
    const Vec3 start = splinePoint(points, 0.0F);
    const Vec3 end = splinePoint(points, 1.0F);
    CHECK_NEAR(start.x, end.x);
    CHECK_NEAR(start.z, end.z);
    // B-Spline: am Segmentanfang (p0 + 4*p1 + p2) / 6.
    CHECK_NEAR(start.x, 10000.0F);
    CHECK_NEAR(start.z, 0.0F);
}

TEST_CASE(race_is_won_after_three_laps_through_all_gates) {
    Race race(track(), 7);
    race.update(race.gate(0), 1.0F);
    CHECK(race.state() == Race::State::Countdown);
    CHECK(race.nextGate() == 0);
    race.update({}, 2.1F);
    for (int lap = 0; lap < Race::kLaps; ++lap) {
        for (int gate = 0; gate < Race::kGates; ++gate) {
            CHECK(race.state() == Race::State::Running);
            race.update(race.gate(gate), kStep);
        }
    }
    CHECK(race.state() == Race::State::Won);
}

TEST_CASE(race_ignores_gates_out_of_order_and_is_lost_by_waiting) {
    Race race(track(), 7);
    race.update({}, Race::kCountdown);
    race.update(race.gate(2), kStep);
    CHECK(race.nextGate() == 0);
    for (int frame = 0; frame < 60 * 200 && race.state() == Race::State::Running; ++frame) {
        race.update({0, 5000, 0}, kStep);
    }
    CHECK(race.state() == Race::State::Lost);
}

TEST_CASE(arlene_wants_the_bunches_in_order) {
    ArleneQuest quest;
    CHECK(quest.wanted().size() == 3);
    CHECK(!quest.handOver([](std::string_view name) { return name != "FGdaff02"; }));
    CHECK(quest.handOver([](std::string_view) { return true; }));
    CHECK(quest.wanted().size() == 4);
    CHECK(quest.hasReceived("fgdaff01"));
    CHECK(!quest.hasReceived("FGrose01"));
    CHECK(quest.handOver([](std::string_view) { return true; }));
    CHECK(quest.handOver([](std::string_view) { return true; }));
    CHECK(quest.done());
    CHECK(quest.wanted().empty());
}

TEST_CASE(flowers_for_arlene_make_the_sauce_appear) {
    std::string ape = "AI_GENERIC\nNAME \"FGarlene\"\nCLASSNAME \"FGarlene\"\nPOS 0, 0, 3000\nEND\n";
    std::vector<std::string> names;
    int x = 0;
    const std::array<std::pair<const char*, int>, 3> bunches{{{"FGdaff0", 3}, {"FGrose0", 4}, {"FGorch0", 5}}};
    for (std::size_t type = 0; type < bunches.size(); ++type) {
        for (int i = 1; i <= bunches[type].second; ++i) {
            x += 1000;
            const std::string name = bunches[type].first + std::to_string(i);
            ape += flower(name.c_str(), static_cast<int>(type), x);
        }
    }
    const auto world = garden(ape);
    Explorer explorer(world);
    CHECK(explorer.place(kGardenLevel, {-3000, 500, 0}));
    const auto sauce = pickupNamed(explorer, "KIsauce");
    CHECK(sauce < explorer.pickups().size());
    CHECK(explorer.isHidden(sauce));
    CHECK(explorer.talk() == Talk::Nobody);
    walkTo(explorer, {0, 0, 2000});
    CHECK(explorer.talk() == Talk::ArleneAsks);
    for (int f = 1; f <= 12; ++f) {
        CHECK(explorer.place(kGardenLevel, {static_cast<float>(f * 1000 - 300), 500, 0}));
        explorer.vacuum({1, 0, 0}, true, 0.5F);
    }
    CHECK(explorer.carriedCount() == 12);
    walkTo(explorer, {0, 0, 2000});
    CHECK(explorer.talk() == Talk::ArleneThanks);
    CHECK(explorer.carriedCount() == 9);
    CHECK(explorer.talk() == Talk::ArleneThanks);
    CHECK(explorer.talk() == Talk::ArleneRewards);
    CHECK(!explorer.isHidden(sauce));
    CHECK(explorer.talk() == Talk::ArleneDone);

    // Der Spielstand behält Sträuße und erschienene Soße.
    Explorer loaded(world);
    CHECK(loaded.restore(parseSave(writeSave(explorer.save()))));
    CHECK(loaded.arlene().done());
    CHECK(!loaded.isHidden(sauce));
    CHECK(loaded.carriedCount() == 0);
}

TEST_CASE(winning_nermals_race_makes_the_pasta_appear) {
    const auto world = garden("AI_GENERIC\nNAME \"FGmail\"\nCLASSNAME \"AI_MAILBOX\"\nPOS -6400, 0, -5000\nEND\n");
    Explorer explorer(world);
    CHECK(explorer.place(kGardenLevel, {-5000, 500, -5000}));
    CHECK(explorer.talk() == Talk::RaceStarts);
    // Nermal ist jetzt weit weg; vor Nermal liefe die Antwort "Rennen läuft".
    CHECK(explorer.talk() == Talk::Nobody);
    CHECK(explorer.place(kGardenLevel, {-5000, 500, -5000}));
    CHECK(explorer.talk() == Talk::RaceRunning);
    CHECK(explorer.place(kGardenLevel, {10000, 500, 0}));
    // Am Start steht die Figur an der Startlinie.
    CHECK_NEAR(explorer.walker().feet.x, 10000.0F);
    CHECK_NEAR(explorer.walker().feet.z, 0.0F);
    const auto pasta = pickupNamed(explorer, "KIpasta");
    CHECK(explorer.isHidden(pasta));
    // Der Spender-Griff holt keine Belohnungen hervor.
    CHECK(explorer.place(kGardenLevel, {1606, 500, 24098}));
    CHECK(!explorer.useGenerator());
    CHECK(explorer.isHidden(pasta));
    for (int i = 0; i < 200; ++i) {
        explorer.update({}, false, kStep);
    }
    for (int lap = 0; lap < Race::kLaps && explorer.race(); ++lap) {
        for (int gate = 0; gate < Race::kGates && explorer.race(); ++gate) {
            const Vec3 target = explorer.race()->gate(gate);
            CHECK(explorer.place(kGardenLevel, target + Vec3{0, 500, 0}));
            explorer.update({}, false, kStep);
        }
    }
    CHECK(explorer.takeRaceResult() == Race::State::Won);
    CHECK(!explorer.takeRaceResult());
    CHECK(!explorer.isHidden(pasta));
}

TEST_CASE(vacuum_fetches_high_things_in_front_only) {
    const auto world = garden(flower("FGdaff01", 0, 2000) + "AI_ARLENEFLOWER\nNAME \"FGrose01\"\nTYPE 1\nPOS -1500, 1800, 0\nEND\n");
    Explorer explorer(world);
    CHECK(explorer.place(kGardenLevel, {0, 500, 0}));
    CHECK(explorer.vacuum({0, 0, 1}, true, 1.0F) == 0);
    explorer.vacuum({1, 0, 0}, false, 1.0F);
    CHECK_NEAR(explorer.suction(), 0.0F);
    // Die Saugkraft läuft an: Nach 0,1 s reicht sie noch nicht bis 2000.
    CHECK(explorer.vacuum({1, 0, 0}, true, 0.1F) == 0);
    CHECK_NEAR(explorer.suction(), 20.0F);
    CHECK(explorer.vacuum({1, 0, 0}, true, 0.4F) == 1);
    CHECK(explorer.isTaken(pickupNamed(explorer, "FGdaff01")));
    // Auch hoch oben, aber nicht hinter der Figur.
    CHECK(explorer.vacuum({-1, 0, 0}, true, 0.1F) == 1);
}

TEST_CASE(root_transform_moves_rewards_and_race_track) {
    const Transform root(90.0F, {1000, 0, 0});
    auto world = garden("", root);
    const auto track_ = world.find(kGardenLevel)->raceTrack();
    CHECK(track_.size() == 8);
    CHECK_NEAR(track_[1].x, root.point({10000, 0, 0}).x);
    CHECK_NEAR(track_[1].z, root.point({10000, 0, 0}).z);
    const Explorer explorer(world);
    const auto sauce = pickupNamed(explorer, "KIsauce");
    CHECK_NEAR(explorer.pickups()[sauce].position.x, root.point({19968, -184, 2720}).x);
    CHECK_NEAR(explorer.pickups()[sauce].position.z, root.point({19968, -184, 2720}).z);
}

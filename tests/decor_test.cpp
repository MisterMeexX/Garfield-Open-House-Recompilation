#include <cmath>

#include "level_fixture.h"
#include "test_framework.h"
#include "world/decor.h"

using garfield::core::Transform;
using namespace garfield::world;

TEST_CASE(decor_pieces_are_found_and_follow_the_root_transform) {
    const std::string ape = "AI_GENERIC\nNAME \"hour\"\nCLASSNAME \"AI_hourhand\"\nMESH \"m\"\nPOS 1000, 200, 0\nEND\n"
                            "AI_GENERIC\nNAME \"minute\"\nCLASSNAME \"AI_minutehand\"\nMESH \"m\"\nPOS 1000, 200, 0\nEND\n"
                            "AI_GENERIC\nNAME \"plant\"\nCLASSNAME \"AI_rocker\"\nMESH \"m\"\nPOS 0, 0, 500\nEND\n"
                            "AI_GENERIC\nNAME \"lamp\"\nCLASSNAME \"AI_lamp\"\nMESH \"m\"\nPOS 0, 0, 900\nEND\n";
    auto level = fixtures::makeLevel(1, ape, {{"m.rws", fixtures::rwModel()}});
    const auto before = findDecor(*level);
    CHECK(before.size() == 3);  // die Lampe gehört nicht dazu
    CHECK(before[0].kind == DecorKind::HourHand && before[1].kind == DecorKind::MinuteHand);
    CHECK_NEAR(before[0].pivot.x, 1000.0F);
    level->setRootTransform(Transform(90.0F, {0, 100, 0}));
    const auto after = findDecor(*level);
    CHECK_NEAR(after[0].pivot.y, before[0].pivot.y + 100.0F);
    CHECK_NEAR(after[0].pivot.z, -before[0].pivot.x);  // +x wird zu -z
    CHECK_NEAR(std::sqrt(garfield::core::dot(after[0].axis, after[0].axis)), 1.0F);
    // Die Drehachse geht mit: Ihre Lage zum Drehpunkt ist die gedrehte z-Achse.
    CHECK_NEAR(after[0].axis.x, before[0].axis.z);
}

TEST_CASE(clock_hands_turn_like_a_clock_and_plants_sway_a_little) {
    DecorCopy hour;
    hour.kind = DecorKind::HourHand;
    DecorCopy minute;
    minute.kind = DecorKind::MinuteHand;
    CHECK_NEAR(decorAngle(minute, 3600.0F), 0.0F);  // volle Umdrehung
    CHECK_NEAR(decorAngle(minute, 900.0F), -90.0F);
    CHECK_NEAR(decorAngle(hour, 3600.0F), -30.0F);
    DecorCopy plant;
    for (float seconds = 0.0F; seconds < 30.0F; seconds += 0.37F) {
        CHECK(std::abs(decorAngle(plant, seconds)) <= 2.001F);
    }
}
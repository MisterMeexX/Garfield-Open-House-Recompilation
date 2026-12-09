#include <cmath>
#include <string>
#include <vector>

#include "level_fixture.h"
#include "test_framework.h"
#include "world/doors.h"

using garfield::core::Transform;
using garfield::core::Vec3;
using namespace garfield::world;

namespace {

// Türöffnung bei x = 0 von z = -900 bis 900. `first` schwingt nach +x, `second` ist die
// gespiegelte Ansicht derselben Öffnung und schwingt nach -x.
DoorCopy door(const char* name, float hingeZ, float tipZ) {
    return {name, 1, 0, {0, 0, hingeZ}, {0, 0, tipZ}, 0.F, 2000.F, 90.F};
}
DoorCopy first() { return door("d", -900, 900); }
DoorCopy second() { return door("d", 900, -900); }

constexpr Vec3 kLeft{-800, 0, 0};
constexpr Vec3 kRight{800, 0, 0};

void wait(DoorSet& doors, Vec3 feet) {
    for (int i = 0; i < 60; ++i) {
        doors.update(1.0F / 60.0F, feet, {});
    }
}

}  // namespace

TEST_CASE(door_opens_and_closes_when_used_from_nearby) {
    DoorSet doors({first()});
    CHECK(!doors.use({-2000, 0, 0}, {1, 0, 0}));  // zu weit weg
    CHECK(!doors.use(kLeft, {-1, 0, 0}));         // abgewandt
    CHECK(doors.openness("d") == 0.F);

    CHECK(doors.use(kLeft, {1, 0, 0}));
    wait(doors, kLeft);
    CHECK(doors.openness("d") == 1.F);
    const auto panels = doors.panels();
    CHECK(panels.size() == 1);
    CHECK(std::abs(panels[0].end.x - 1800.F) < 0.1F);
    CHECK(std::abs(panels[0].end.z + 900.F) < 0.1F);

    CHECK(doors.use(kLeft, {1, 0, 0}));  // vom Durchgang aus wieder schließen
    wait(doors, kLeft);
    CHECK(doors.openness("d") == 0.F);
}

TEST_CASE(door_waits_while_the_figure_is_in_its_way) {
    DoorSet doors({first()});
    CHECK(doors.use(kRight, {-1, 0, 0}));
    wait(doors, kRight);
    CHECK(doors.openness("d") < 1.F);

    wait(doors, kLeft);  // aus dem Weg gegangen
    CHECK(doors.openness("d") == 1.F);
}

TEST_CASE(two_views_of_one_opening_use_the_one_swinging_away) {
    for (const bool fromLeft : {true, false}) {
        DoorSet doors({first(), second()});
        CHECK(doors.panels().size() == 2);
        const Vec3 feet = fromLeft ? kLeft : kRight;
        CHECK(doors.use(feet, feet * -1.0F));
        wait(doors, feet);
        CHECK(doors.openness("d") == 1.F);
        CHECK(doors.panels().size() == 1);
        CHECK(doors.pose(0).present == fromLeft);
        CHECK(doors.pose(1).present == !fromLeft);
    }
}

TEST_CASE(of_two_neighbouring_leaves_the_one_swinging_away_opens) {
    for (const bool fromLeft : {true, false}) {
        DoorSet doors({door("d", -1800, 0), door("d", 1800, 0)});
        const Vec3 feet = fromLeft ? kLeft : kRight;
        CHECK(doors.use(feet, feet * -1.0F));
        wait(doors, feet);
        CHECK(doors.openness("d") == 1.F);
        CHECK(doors.panels().size() == 2);  // der andere Flügel bleibt zu und fest
        CHECK((doors.pose(0).angleDegrees != 0.F) == fromLeft);
        CHECK((doors.pose(1).angleDegrees != 0.F) == !fromLeft);
    }
}

TEST_CASE(a_door_panel_blocks_only_lines_that_pass_through_it) {
    DoorSet doors({first()});  // bei x = 0, z = -900 bis 900, Höhe 0 bis 2000
    const auto panel = doors.panels().front();
    CHECK(panelBlocks(panel, {-500, 500, 0}, {500, 500, 0}));
    CHECK(!panelBlocks(panel, {-500, 500, 0}, {-100, 500, 0}));   // endet davor
    CHECK(!panelBlocks(panel, {-500, 500, 1500}, {500, 500, 1500}));  // daneben
    CHECK(!panelBlocks(panel, {-500, 2500, 0}, {500, 2500, 0}));  // darüber
}

TEST_CASE(locked_door_reports_itself_and_stays_shut) {
    DoorSet doors({first()});
    doors.setLocked("d", true);
    const auto action = doors.use(kLeft, {1, 0, 0});
    CHECK(!action);
    CHECK(action.locked && action.door == "d");
    wait(doors, kLeft);
    CHECK(doors.openness("d") == 0.F);

    doors.setLocked("d", false);
    CHECK(doors.use(kLeft, {1, 0, 0}));
    wait(doors, kLeft);
    CHECK(doors.openness("d") == 1.F);
}

TEST_CASE(walker_is_stopped_by_a_closed_door) {
    const CollisionWorld floor({{Vec3{-3000, 0, -2000}, Vec3{-3000, 0, 2000}, Vec3{3000, 0, 2000}},
                                {Vec3{-3000, 0, -2000}, Vec3{3000, 0, 2000}, Vec3{3000, 0, -2000}}});
    DoorSet doors({first()});
    const auto closed = doors.panels();
    Walker walker{{-1000, 0, 0}, 0.F, true};
    for (int i = 0; i < 60; ++i) {
        moveWalker(walker, floor, {3000, 0, 0}, false, 1.0F / 60.0F, {}, closed);
    }
    CHECK(std::abs(walker.feet.x + 310.F) < 2.F);  // Radius plus halbe Türdicke
}

TEST_CASE(doors_are_read_with_the_root_transform) {
    const auto level = fixtures::makeLevel(1, "AI_LOCKEDDOOR\nNAME \"d\"\nMESH \"m\"\nPOS 100, 0, 0\nDIR -1\nMAX 90\nEND\n",
                                           {{"m.rws", fixtures::rwModel()}});
    level->setRootTransform(Transform(90.F, {0, 1000, 0}));
    const auto doors = findDoors(*level);

    CHECK(doors.size() == 1);
    CHECK_NEAR(doors[0].hinge.z, -100.F);
    CHECK_NEAR(doors[0].tip.z, -110.F);
    CHECK_NEAR(doors[0].bottom, 1005.F);
    CHECK_NEAR(doors[0].top, 1015.F);
    CHECK_NEAR(doors[0].swingDegrees, -90.F);
}

TEST_CASE(openers_are_free_doors_with_swing_and_side) {
    const auto level = fixtures::makeLevel(
        1, "AI_OPENER\nNAME \"left\"\nMESH \"m\"\nPOS 0, 0, 0\nSWING 30\nDIR 0\nTYPE 0\nEND\n"
           "AI_OPENER\nNAME \"right\"\nMESH \"m\"\nPOS 500, 0, 0\nSWING 60\nDIR 1\nTYPE 0\nEND\n",
        {{"m.rws", fixtures::rwModel()}});
    const auto doors = findDoors(*level);
    CHECK(doors.size() == 2);
    CHECK_NEAR(doors[0].swingDegrees, -30.F);
    CHECK_NEAR(doors[1].swingDegrees, 60.F);
}

TEST_CASE(only_free_cupboard_doors_with_a_vertical_axis_are_doors) {
    const auto level = fixtures::makeLevel(
        1, "AI_DOOR\nNAME \"cup\"\nMESH \"m\"\nPOS 0, 0, 0\nFREE TRUE\nAXIS 2\nDIR -1\nEND\n"
           "AI_DOOR\nNAME \"lid\"\nMESH \"m\"\nPOS 0, 0, 0\nFREE TRUE\nAXIS 3\nDIR 1\nEND\n"
           "AI_DOOR\nNAME \"triggered\"\nMESH \"m\"\nPOS 0, 0, 0\nFREE FALSE\nAXIS 2\nDIR 1\nEND\n",
        {{"m.rws", fixtures::rwModel()}});
    const auto doors = findDoors(*level);

    CHECK(doors.size() == 1);
    CHECK(doors[0].name == "cup");
    CHECK_NEAR(doors[0].swingDegrees, -90.F);  // ohne MAX ein rechter Winkel
    CHECK(doors[0].latches);                   // nur AI_DOOR rastet ein
}

TEST_CASE(cupboard_doors_latch_once_when_they_fall_shut) {
    auto cupboard = first();
    cupboard.latches = true;
    DoorSet doors({cupboard});
    CHECK(doors.use(kLeft, {1, 0, 0}));
    wait(doors, kLeft);
    CHECK(doors.takeLatches() == 0);  // Öffnen rastet nicht ein
    CHECK(doors.use(kLeft, {1, 0, 0}));
    wait(doors, kLeft);
    CHECK(doors.takeLatches() == 1);
    wait(doors, kLeft);
    CHECK(doors.takeLatches() == 0);

    DoorSet room({first()});  // Raumtüren (AI_LOCKEDDOOR, AI_OPENER) bleiben still
    CHECK(room.use(kLeft, {1, 0, 0}));
    wait(room, kLeft);
    CHECK(room.use(kLeft, {1, 0, 0}));
    wait(room, kLeft);
    CHECK(room.takeLatches() == 0);
}

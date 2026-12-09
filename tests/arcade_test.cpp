#include <algorithm>
#include <cmath>

#include "game/arcade.h"
#include "test_framework.h"

using namespace garfield::game;

namespace {

constexpr float kStep = 1.0F / 50.0F;

// Lässt den Stapel ohne Eingabe fallen, bis er aufsetzt (der nächste Stapel bleibt oben); gibt die Ereignisse zurück.
std::vector<ArcadeEvent> dropStack(ArcadeGame& game, bool fast = true) {
    std::vector<ArcadeEvent> all;
    for (int i = 0; i < 50 * 30; ++i) {
        const auto events = game.update(kStep, 0, false, fast);
        all.insert(all.end(), events.begin(), events.end());
        if (std::ranges::find(events, ArcadeEvent::Landed) != events.end()) {
            break;  // genau ein Stapel
        }
    }
    return all;
}

// Wartet, bis das Verschwinden und Nachrutschen vorbei ist.
void settle(ArcadeGame& game) {
    for (int i = 0; i < 50 * 30 && game.phase() == ArcadePhase::Clearing; ++i) {
        game.update(kStep, 0, false, false);
    }
}

int count(const ArcadeGame& game) {
    int n = 0;
    for (int row = 0; row < kWellRows; ++row) {
        for (int column = 0; column < kWellColumns; ++column) {
            n += game.cell(column, row) >= 0 ? 1 : 0;
        }
    }
    return n;
}

}  // namespace

TEST_CASE(levels_differ_in_colours_and_speed_like_in_the_program) {
    CHECK(arcadeRules(ArcadeLevel::Easy).types == 5);
    CHECK(arcadeRules(ArcadeLevel::Normal).types == 6);
    CHECK(arcadeRules(ArcadeLevel::Hard).types == 8);
    CHECK_NEAR(arcadeRules(ArcadeLevel::Easy).unitsPerFrame, 6.0F);
    CHECK_NEAR(arcadeRules(ArcadeLevel::Normal).unitsPerFrame, 8.0F);
    CHECK_NEAR(arcadeRules(ArcadeLevel::Hard).unitsPerFrame, 10.0F);
}

TEST_CASE(a_round_scores_triangular_times_level_plus_one) {
    CHECK(roundScore(ArcadeLevel::Easy, 3) == 6);
    CHECK(roundScore(ArcadeLevel::Easy, 4) == 10);
    CHECK(roundScore(ArcadeLevel::Normal, 4) == 20);
    CHECK(roundScore(ArcadeLevel::Hard, 3) == 18);
    CHECK(roundScore(ArcadeLevel::Hard, 0) == 0);
}

TEST_CASE(the_well_has_five_columns_and_sixteen_rows_of_fifty_units) {
    CHECK_NEAR(cellX(2), 0.0F);
    CHECK_NEAR(cellX(4) - cellX(0), 200.0F);
    CHECK_NEAR(cellY(15) - cellY(0), 750.0F);
    CHECK_NEAR(cellY(0) + cellY(15), 0.0F);
}

TEST_CASE(a_new_stack_has_three_different_colours_at_the_top) {
    for (std::uint32_t seed = 1; seed < 60; ++seed) {
        ArcadeGame game(ArcadeLevel::Hard, seed);
        CHECK(game.hasStack());
        const auto& types = game.stackTypes();
        CHECK(types[0] != types[1] && types[1] != types[2] && types[0] != types[2]);
        for (const int type : types) {
            CHECK(type >= 0 && type < 8);
        }
        CHECK(game.stackColumn() >= 0 && game.stackColumn() < kWellColumns);
        CHECK_NEAR(game.stackY(), cellY(kWellRows - 1));
    }
}

TEST_CASE(the_stack_moves_sideways_inside_the_well_and_rotates_its_colours) {
    ArcadeGame game(ArcadeLevel::Easy, 5);
    for (int i = 0; i < 6; ++i) {
        game.update(kStep, -1, false, false);
    }
    CHECK(game.stackColumn() == 0);
    game.update(kStep, 1, false, false);
    CHECK(game.stackColumn() == 1);
    for (int i = 0; i < 6; ++i) {
        game.update(kStep, 1, false, false);
    }
    CHECK(game.stackColumn() == kWellColumns - 1);

    const auto before = game.stackTypes();
    const auto events = game.update(kStep, 0, true, false);
    CHECK(std::ranges::find(events, ArcadeEvent::Rotated) != events.end());
    const auto after = game.stackTypes();
    CHECK(after[0] == before[1] && after[1] == before[2] && after[2] == before[0]);
}

TEST_CASE(the_stack_falls_at_the_speed_of_the_level_and_faster_when_asked) {
    ArcadeGame slow(ArcadeLevel::Easy, 3);
    const float start = slow.stackY();
    slow.update(1.0F, 0, false, false);
    CHECK_NEAR(start - slow.stackY(), 6.0F * 50.0F);  // 6 Einheiten je Bild, 50 Bilder
    ArcadeGame normal(ArcadeLevel::Easy, 3);
    normal.update(0.2F, 0, false, false);
    ArcadeGame fast(ArcadeLevel::Easy, 3);
    fast.update(0.2F, 0, false, true);
    CHECK(start - fast.stackY() > start - normal.stackY() + 100.0F);
}

TEST_CASE(a_landing_stack_fills_the_three_lowest_cells_of_its_column) {
    ArcadeGame game(ArcadeLevel::Normal, 9);
    const int column = game.stackColumn();
    const auto types = game.stackTypes();
    const auto events = dropStack(game);
    CHECK(std::ranges::find(events, ArcadeEvent::Landed) != events.end());
    // Oben im Stapel = oben im Brunnen.
    CHECK(game.cell(column, 2) == types[0]);
    CHECK(game.cell(column, 1) == types[1]);
    CHECK(game.cell(column, 0) == types[2]);
    CHECK(count(game) == 3);
    CHECK(game.hasStack());  // der nächste Stapel kommt sofort
}

TEST_CASE(three_equal_colours_in_a_row_disappear_and_score) {
    // Spielt so, dass in Zeile 0 dreimal dieselbe Farbe nebeneinander liegt.
    ArcadeGame game(ArcadeLevel::Easy, 21);
    int target = -1;
    int next = 0;
    for (int stacks = 0; stacks < 40 && game.score() == 0 && game.phase() != ArcadePhase::Over; ++stacks) {
        if (game.phase() == ArcadePhase::Clearing) {
            settle(game);
            continue;
        }
        const auto types = game.stackTypes();
        if (target < 0) {
            target = types[2];
        }
        const bool has = std::ranges::find(types, target) != types.end();
        int wanted = has && next < 3 ? next : 4;
        for (int i = 0; i < 3 && has && next < 3 && game.stackTypes()[2] != target; ++i) {
            game.update(kStep, 0, true, false);
        }
        for (int i = 0; i < 8; ++i) {
            game.update(kStep, game.stackColumn() < wanted ? 1 : game.stackColumn() > wanted ? -1 : 0, false, false);
        }
        if (has && next < 3 && game.stackColumn() == next) {
            ++next;
        }
        dropStack(game);
    }
    settle(game);
    CHECK(game.score() >= roundScore(ArcadeLevel::Easy, 3));
    CHECK(game.phase() != ArcadePhase::Clearing);
}

TEST_CASE(cleared_cells_let_the_ones_above_fall_down) {
    ArcadeGame game(ArcadeLevel::Easy, 21);
    // Nach jedem abgeschlossenen Zug gibt es keine Lücken in den Spalten.
    for (int stacks = 0; stacks < 12 && game.phase() != ArcadePhase::Over; ++stacks) {
        if (game.phase() == ArcadePhase::Clearing) {
            settle(game);
        }
        game.update(kStep, stacks % 2 == 0 ? 1 : -1, stacks % 3 == 0, false);
        dropStack(game);
        settle(game);
        for (int column = 0; column < kWellColumns; ++column) {
            bool gap = false;
            for (int row = 0; row < kWellRows; ++row) {
                if (game.cell(column, row) < 0) {
                    gap = true;
                } else {
                    CHECK(!gap);
                }
            }
        }
    }
}

TEST_CASE(the_game_ends_when_the_spawn_row_is_blocked_in_every_column) {
    ArcadeGame game(ArcadeLevel::Hard, 2);
    for (int stacks = 0; stacks < 400 && game.phase() != ArcadePhase::Over; ++stacks) {
        if (game.phase() == ArcadePhase::Clearing) {
            settle(game);
            continue;
        }
        dropStack(game);
    }
    CHECK(game.phase() == ArcadePhase::Over);
    CHECK(!game.hasStack());
    CHECK(game.update(1.0F, 1, true, true).empty());
    // Die Spalten dürfen nicht über den Rand gewachsen sein.
    CHECK(count(game) <= kWellColumns * kWellRows);
}

TEST_CASE(a_turn_with_thirteen_points_earns_a_praise_once) {
    int praised = 0;
    for (std::uint32_t seed = 1; seed < 40 && praised == 0; ++seed) {
        ArcadeGame game(ArcadeLevel::Hard, seed);  // hoher Faktor: schon ein Dreier gibt 18 Punkte
        for (int stacks = 0; stacks < 60 && game.phase() != ArcadePhase::Over && praised == 0; ++stacks) {
            if (game.phase() == ArcadePhase::Clearing) {
                settle(game);
            } else {
                game.update(kStep, static_cast<int>(seed + static_cast<std::uint32_t>(stacks)) % 3 - 1, false, false);
                dropStack(game);
            }
            if (const auto praise = game.takePraise()) {
                CHECK(*praise >= 0 && *praise <= 2);
                CHECK(game.score() >= 13);
                CHECK(!game.takePraise());
                ++praised;
            }
        }
    }
    CHECK(praised == 1);
}

TEST_CASE(high_scores_are_sorted_limited_and_round_trip) {
    ArcadeScores scores;
    CHECK(!scores.qualifies(ArcadeLevel::Easy, 0));
    for (int i = 1; i <= 5; ++i) {
        CHECK(scores.add(ArcadeLevel::Easy, "AAA", i * 100).has_value());
    }
    CHECK(!scores.qualifies(ArcadeLevel::Easy, 100));  // gleich dem letzten: kommt nicht hinein
    CHECK(scores.qualifies(ArcadeLevel::Easy, 150));
    CHECK(scores.add(ArcadeLevel::Easy, "BOB", 350) == 2);
    CHECK(scores.table(ArcadeLevel::Easy).size() == 5);
    CHECK(scores.table(ArcadeLevel::Easy)[2].name == "BOB");
    CHECK(scores.table(ArcadeLevel::Easy).back().score == 200);
    CHECK(scores.table(ArcadeLevel::Hard).empty());
    scores.add(ArcadeLevel::Hard, "ZED", 70);

    const auto copy = ArcadeScores::parse(scores.write());
    CHECK(copy.table(ArcadeLevel::Easy).size() == 5);
    CHECK(copy.table(ArcadeLevel::Easy)[2].name == "BOB" && copy.table(ArcadeLevel::Easy)[2].score == 350);
    CHECK(copy.table(ArcadeLevel::Hard)[0].name == "ZED");
    CHECK(ArcadeScores::parse("quatsch hier 12\nnormal AB x\n").table(ArcadeLevel::Normal).empty());
}

TEST_CASE(name_entry_picks_three_letters_and_can_erase) {
    NameEntry entry;
    CHECK(entry.letter() == 'A');
    entry.previous();
    CHECK(entry.letter() == 'Z');
    entry.next();
    entry.next();
    CHECK(entry.letter() == 'B');
    entry.confirm();
    entry.next();
    entry.confirm();
    CHECK(entry.name() == "BC" && !entry.done());
    entry.erase();
    CHECK(entry.name() == "B");
    entry.confirm();
    entry.confirm();
    CHECK(entry.done() && entry.name() == "BCC");
    entry.confirm();  // über die Länge hinaus nichts mehr
    CHECK(entry.name() == "BCC");
}
#include <algorithm>
#include <cmath>

#include "game/arcade.h"
#include "test_framework.h"

using namespace garfield::game;

namespace {

// Spielt ohne Eingabe, bis etwas Bestimmtes eintrifft oder die Zeit um ist.
bool run(ArcadeGame& game, float seconds, ArcadeEvent wanted, float steer = 0.0F) {
    for (float t = 0.0F; t < seconds; t += 1.0F / 60.0F) {
        for (const auto event : game.update(1.0F / 60.0F, steer, false)) {
            if (event == wanted) {
                return true;
            }
        }
    }
    return false;
}

// Führt den Schläger dem Ball nach, damit er nie verloren geht.
void autoplay(ArcadeGame& game, float seconds) {
    for (float t = 0.0F; t < seconds && game.phase() != ArcadePhase::Cleared && game.phase() != ArcadePhase::Over;
         t += 1.0F / 60.0F) {
        // Der Ball trifft den Schläger mal links, mal rechts von der Mitte, damit er alle Spalten erreicht.
        const float aim = 45.0F * std::sin(t * 1.7F);
        const float error = game.ballX() - aim - game.paddleX();
        game.update(1.0F / 60.0F, std::clamp(error / 20.0F, -1.0F, 1.0F), game.phase() == ArcadePhase::Serving);
    }
}

}  // namespace

TEST_CASE(levels_differ_in_rows_speed_and_paddle) {
    const auto easy = arcadeRules(ArcadeLevel::Easy);
    const auto hard = arcadeRules(ArcadeLevel::Hard);
    CHECK(easy.rows < hard.rows);
    CHECK(easy.ballSpeed < hard.ballSpeed);
    CHECK(easy.paddleWidth > hard.paddleWidth);
    ArcadeGame game(ArcadeLevel::Hard, 1);
    CHECK(game.bricks().size() == 13 * 8);
    CHECK(game.bricks().front().hits == 2 && game.bricks().back().hits == 1);
    CHECK(game.bricks().front().type == 8 && game.bricks().back().type == 1);
}

TEST_CASE(the_ball_waits_on_the_paddle_until_launched) {
    ArcadeGame game(ArcadeLevel::Easy, 7);
    CHECK(game.phase() == ArcadePhase::Serving);
    game.update(0.5F, 1.0F, false);  // der Schläger fährt, der Ball mit
    CHECK(game.paddleX() > 100.0F);
    CHECK_NEAR(game.ballX(), game.paddleX());
    const auto events = game.update(0.01F, 0.0F, true);
    CHECK(!events.empty() && events.front() == ArcadeEvent::BallServed);
    CHECK(game.phase() == ArcadePhase::Playing);
}

TEST_CASE(the_paddle_stays_inside_the_field) {
    ArcadeGame game(ArcadeLevel::Normal, 7);
    game.update(5.0F, 1.0F, false);
    CHECK(game.paddleX() + game.paddleWidth() / 2.0F <= kFieldWidth / 2.0F + 0.01F);
    game.update(10.0F, -1.0F, false);
    CHECK(game.paddleX() - game.paddleWidth() / 2.0F >= -kFieldWidth / 2.0F - 0.01F);
}

TEST_CASE(an_unreturned_ball_costs_lives_until_game_over) {
    ArcadeGame game(ArcadeLevel::Easy, 3);
    for (int life = 0; life < kArcadeLives; ++life) {
        CHECK(game.lives() == kArcadeLives - life);
        game.update(0.01F, 0.0F, true);
        // Der Schläger bleibt in der Ecke; der Ball fliegt vorbei, trifft Würfel oder Wände und fällt irgendwann.
        game.update(0.0F, 0.0F, false);
        bool lost = false;
        for (int i = 0; i < 60 * 120 && !lost; ++i) {
            for (const auto event : game.update(1.0F / 60.0F, -1.0F, false)) {
                lost = lost || event == ArcadeEvent::BallLost;
            }
        }
        CHECK(lost);
    }
    CHECK(game.phase() == ArcadePhase::Over);
    CHECK(game.lives() == 0);
}

TEST_CASE(bricks_score_by_type_and_tough_ones_need_two_hits) {
    ArcadeGame game(ArcadeLevel::Hard, 5);
    autoplay(game, 40.0F);
    CHECK(game.score() > 0);
    CHECK(game.score() % 10 == 0);
    CHECK(game.bricksLeft() < game.bricks().size());
    // Jeder zerstörte Würfel zählt seinen Typ mal zehn.
    int expected = 0;
    for (const auto& brick : game.bricks()) {
        if (!brick.alive) {
            expected += brick.type * 10;
        }
    }
    CHECK(game.score() == expected);
}

TEST_CASE(clearing_the_wall_ends_the_game_with_a_grade_by_lives_left) {
    ArcadeGame game(ArcadeLevel::Easy, 11);
    CHECK(!game.grade());
    autoplay(game, 60.0F * 20.0F);
    CHECK(game.phase() == ArcadePhase::Cleared);
    CHECK(game.bricksLeft() == 0);
    CHECK(game.grade() && *game.grade() == 2);  // alle drei Leben übrig: SUPERB
    CHECK(game.update(1.0F, 0.0F, true).empty());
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
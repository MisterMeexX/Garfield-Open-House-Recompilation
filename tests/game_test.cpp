#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "game/controls.h"
#include "game/jigsaw.h"
#include "game/jigsaw_cut.h"
#include "game/menu.h"
#include "game/session.h"
#include "game/settings.h"
#include "game/speedrun.h"
#include "level_fixture.h"
#include "render/overlay.h"
#include "test_framework.h"
#include "world/motion.h"

using garfield::core::Transform;
using garfield::core::Vec3;
using namespace garfield::game;
namespace world = garfield::world;

namespace {

constexpr float kStep = 1.0F / 60.0F;
constexpr int kRoom = 13;

fixtures::Bytes floorMesh() {
    const std::vector<std::array<Vec3, 3>> triangles{
        {Vec3{-40000, 0, -40000}, Vec3{-40000, 0, 40000}, Vec3{40000, 0, 40000}},
        {Vec3{-40000, 0, -40000}, Vec3{40000, 0, 40000}, Vec3{40000, 0, -40000}}};
    return fixtures::collisionMesh(triangles);
}

std::string generic(const char* name, const char* className, int x, int z) {
    return std::string("AI_GENERIC\nNAME \"") + name + "\"\nCLASSNAME \"" + className + "\"\nPOS " +
           std::to_string(x) + ", 0, " + std::to_string(z) + "\nEND\n";
}

world::World room(const std::string& ape, const Transform& root = {}) {
    world::World result;
    result.add(fixtures::makeLevel(kRoom, ape, {{"c.bin", floorMesh()}, {"m.rws", fixtures::rwModel()}}, {}));
    if (root.yawDegrees() != 0.0F || root.translation().x != 0.0F) {
        result.find(kRoom)->setRootTransform(root);
    }
    return result;
}

// Spielt die Menüeingaben der Reihe nach durch und liefert das letzte Kommando.
Command press(Menu& menu, const MenuContext& context, Session& session, std::initializer_list<MenuInput> inputs) {
    Command last = Command::None;
    for (const auto input : inputs) {
        last = menu.input(input, context, session);
    }
    return last;
}

}  // namespace

TEST_CASE(settings_survive_writing_and_ignore_garbage) {
    Settings settings;
    settings.language = Language::French;
    settings.timer = HouseTimer::Long;
    settings.graphics = Graphics::Retro;
    settings.speedrun = true;
    settings.odieTamed = true;
    settings.skipLauncher = true;
    settings.music = 3;
    settings.sound = 0;
    const auto read = parseSettings(writeSettings(settings) + "nonsense 12\nmusic abc\n");
    CHECK(read.language == Language::French);
    CHECK(read.timer == HouseTimer::Long);
    CHECK(read.graphics == Graphics::Retro);
    CHECK(read.speedrun);
    CHECK(read.odieTamed);
    CHECK(read.skipLauncher);
    CHECK(read.sound == 0);
    CHECK(parseSettings("").language == Language::English);
    CHECK_NEAR(timerSeconds(HouseTimer::Off), 0.0F);
    CHECK_NEAR(timerSeconds(Settings{}.timer), 30600.0F);  // Dauer aus dem Programm der Disc

    applyPresetOriginal(settings);
    CHECK(settings.graphics == Graphics::Original);
    CHECK(settings.timer == HouseTimer::Original);
    CHECK(!settings.odieTamed);
    CHECK(!settings.speedrun);

    applyPresetComfort(settings);
    CHECK(settings.graphics == Graphics::Hd);
    CHECK(settings.timer == HouseTimer::Standard);
    CHECK(settings.odieTamed);
    CHECK(!settings.speedrun);
}

TEST_CASE(speedrun_clock_stands_in_menus_and_keeps_best_times) {
    CHECK(formatTime(0.0) == "00:00.00");
    CHECK(formatTime(83.456) == "01:23.45" || formatTime(83.456) == "01:23.46");
    CHECK(formatTime(3601.0) == "1:00:01.00");
    Speedrun run;
    run.tick(10.0, true);
    run.tick(100.0, false);
    CHECK_NEAR(static_cast<float>(run.elapsed()), 10.0F);
    BestTimes best;
    CHECK(run.reach(true, false, false, best));
    run.tick(5.0, true);
    CHECK(!run.finished());
    CHECK(run.reach(true, true, true, best));
    CHECK(run.finished());
    CHECK_NEAR(static_cast<float>(*run.split(Goal::Tasks)), 10.0F);
    CHECK_NEAR(static_cast<float>(*run.split(Goal::Everything)), 15.0F);
    const auto read = parseBestTimes(writeBestTimes(best));
    CHECK_NEAR(static_cast<float>(*read.seconds[0]), 10.0F);
    // Ein geladener Stand zählt nicht für Bestzeiten.
    run.start();
    run.invalidate();
    run.tick(1.0, true);
    CHECK(!run.reach(true, true, true, best));
    CHECK_NEAR(static_cast<float>(*best.seconds[0]), 10.0F);
}

TEST_CASE(jigsaw_boards_have_the_original_piece_counts_and_pieces_are_placed_from_the_tray) {
    const std::array<int, 3> pieces{48, 30, 20};
    for (int index = 0; index < 3; ++index) {
        JigsawBoard board(index, 99);
        CHECK(board.pieces() == pieces[static_cast<std::size_t>(index)]);
        CHECK(!board.solved());
        CHECK(board.tray().size() == static_cast<std::size_t>(board.pieces()));
        // Ein Teil an der falschen Stelle rastet nicht ein und bleibt in der Hand.
        const int first = *board.current();
        CHECK(board.accept() == Drop::Picked);
        board.moveHand(-1000.0F, -1000.0F);
        const auto far = board.target(first);
        if (std::hypot(far.x, far.y) > kJigsawSnap) {
            CHECK(board.accept() == Drop::Rejected);
            CHECK(board.carrying());
        }
        CHECK(board.giveBack());
        CHECK(!board.giveBack());
        // Alle Teile der Reihe nach an ihren Platz bringen.
        int placed = 0;
        while (const auto piece = board.current()) {
            const auto target = board.target(*piece);
            CHECK(board.accept() == Drop::Picked);
            board.moveHand(target.x - board.hand().x, target.y - board.hand().y);
            const auto result = board.accept();
            ++placed;
            CHECK(result == (placed == board.pieces() ? Drop::Done : Drop::Placed));
            CHECK(board.isPlaced(*piece));
        }
        CHECK(board.solved());
        CHECK(board.tray().empty());
    }
}

TEST_CASE(partly_laid_boards_are_restored_from_the_list_of_placed_pieces) {
    JigsawBoard board(2, 5);
    for (int i = 0; i < 7; ++i) {
        const auto target = board.target(*board.current());
        board.accept();
        board.moveHand(target.x - board.hand().x, target.y - board.hand().y);
        CHECK(board.accept() == Drop::Placed);
    }
    const auto placed = board.placedPieces();
    CHECK(placed.size() == 7);
    JigsawBoard other(2, 5);
    const std::array<int, 3> junk{-4, 999, 3};
    other.restore(junk);
    CHECK(other.placed() == 1 && other.isPlaced(3));
    other.restore(placed);
    CHECK(other.placedPieces() == placed);
    CHECK(other.tray().size() == 13);
    CHECK(!other.carrying());
}

TEST_CASE(tray_browsing_wraps_around_and_stops_while_a_piece_is_held) {
    JigsawBoard board(2, 5);
    const auto first = *board.current();
    board.browse(-1);
    CHECK(*board.current() == board.tray().back());
    board.browse(1);
    CHECK(*board.current() == first);
    board.accept();
    board.browse(1);
    CHECK(*board.current() == first);
}

TEST_CASE(masks_are_cut_into_one_piece_per_colour_region) {
    // 6 x 4 Punkte: zwei Teile (rot, blau), dazu ein einzelner Punkt anderer Farbe (Kantenglättung).
    const std::uint32_t red = 0xFF0000FF;
    const std::uint32_t blue = 0xFFFF0000;
    std::vector<std::uint32_t> mask(6 * 4, red);
    for (int y = 0; y < 4; ++y) {
        for (int x = 3; x < 6; ++x) {
            mask[static_cast<std::size_t>(y * 6 + x)] = blue;
        }
    }
    mask[0] = 0xFF00FF00;
    mask[23] = 0x00000000;  // durchsichtig
    const auto pieces = cutPieces(mask, 6, 4, 4);
    CHECK(pieces.size() == 2);
    CHECK(pieces[0].width == 3 && pieces[0].height == 4);
    CHECK(pieces[1].x == 3);
    CHECK_NEAR(pieces[1].center().x, 4.5F);
    CHECK(pieces[0].coverage[0] == 0);  // der einzelne Punkt gehört keinem Teil
    CHECK(pieces[0].coverage[1] == 255);
    CHECK(cutPieces(mask, 7, 4).empty());
    // Zwei getrennte Flächen derselben Farbe sind zwei Teile.
    std::vector<std::uint32_t> twin(9, red);
    twin[1] = twin[4] = twin[7] = blue;
    CHECK(cutPieces(twin, 3, 3, 1).size() == 3);
}

TEST_CASE(the_puzzle_table_opens_the_next_board_when_enough_pieces_are_found) {
    std::array<JigsawBoard, 3> boards{JigsawBoard(0, 1), JigsawBoard(1, 2), JigsawBoard(2, 3)};
    CHECK(!boardToOpen(49, boards));
    CHECK(*boardToOpen(50, boards) == 2);  // zuerst das kleinste Brett mit 20 Teilen
    boards[2].solve();
    CHECK(*boardToOpen(60, boards) == 1);
    boards[1].solve();
    CHECK(*boardToOpen(60, boards) == 0);
    boards[0].solve();
    CHECK(!boardToOpen(60, boards));
}
TEST_CASE(session_saves_boards_and_house_time) {
    const auto level = room("");
    world::Explorer start(level);
    CHECK(start.place(kRoom, {0, 500, 0}));
    Session session{start};
    Settings settings;
    settings.timer = HouseTimer::Standard;
    BestTimes best;
    session.advance(100.0F, true, best);
    session.advance(100.0F, false, best);
    CHECK_NEAR(session.timeLeft(settings), 3500.0F);
    session.board(2).solve();
    // Ein halb gelegtes Brett: zwei Teile liegen, eines davon wird gerade gehalten.
    auto& half = session.board(1);
    for (int i = 0; i < 2; ++i) {
        const auto target = half.target(*half.current());
        half.accept();
        half.moveHand(target.x - half.hand().x, target.y - half.hand().y);
        half.accept();
    }
    half.accept();
    Session other{start};
    CHECK(other.load(session.save()));
    CHECK(other.board(2).solved());
    CHECK(!other.board(0).solved());
    CHECK(other.board(1).placedPieces() == half.placedPieces());
    CHECK(other.board(1).placedPieces().size() == 2 && !other.board(1).carrying());
    CHECK_NEAR(other.timeLeft(settings), 3500.0F);
    CHECK(!other.speedrun().valid());
    CHECK(!other.load("kein Spielstand"));
}

TEST_CASE(puzzle_table_follows_the_rooms_root_transform) {
    const Transform root(90.0F, {5000, 0, 0});
    const auto level = room(generic("GRJSAW01", "AI_jigpuzzle", 8000, 0), root);
    Session session{world::Explorer(level)};
    const Vec3 table = root.point({8000, 0, 0});
    CHECK(session.explorer().place(kRoom, table + Vec3{500, 500, 0}));
    // Ohne Puzzleteile öffnet der Tisch nichts, das Spiel sagt dafür Zeile 704.
    CHECK(!session.use({0, 0, 1}));
    CHECK(session.message() && session.message()->textId == 704);
    CHECK(session.explorer().atPuzzleTable());
    CHECK(session.explorer().place(kRoom, {8000, 500, 0}));
    CHECK(!session.explorer().atPuzzleTable());
}

TEST_CASE(menu_walks_through_title_options_and_pause) {
    const auto level = room("");
    Session session{world::Explorer(level)};
    const Texts texts;
    Settings settings;
    const std::vector<Language> languages{Language::English, Language::German};
    const BestTimes best;
    const MenuContext context{texts, session, settings, languages, best, false};

    Menu menu;
    menu.show(Screen::Title);
    CHECK(menu.lines(context).front().selected);
    // Neues Spiel, Puzzle, Minispiel, Optionen, Beenden.
    CHECK(menu.lines(context).size() == 5);
    press(menu, context, session, {MenuInput::Down, MenuInput::Down, MenuInput::Down, MenuInput::Accept});
    CHECK(menu.screen() == Screen::Options);
    CHECK(press(menu, context, session, {MenuInput::Right}) == Command::SettingsChanged);
    CHECK(settings.language == Language::German);
    press(menu, context, session, {MenuInput::Right});
    CHECK(settings.language == Language::English);
    press(menu, context, session, {MenuInput::Down, MenuInput::Left});
    CHECK(settings.timer == HouseTimer::Off);
    press(menu, context, session, {MenuInput::Back});
    CHECK(menu.screen() == Screen::Title);
    CHECK(press(menu, context, session, {MenuInput::Accept}) == Command::NewGame);
    CHECK(!menu.open());

    menu.show(Screen::Pause);
    // "Laden" ist ohne Spielstand gesperrt und wird übersprungen.
    press(menu, context, session, {MenuInput::Down, MenuInput::Down, MenuInput::Down});
    CHECK(menu.lines(context)[4].selected);
    CHECK(press(menu, context, session, {MenuInput::Back}) == Command::Resume);
    CHECK(!menu.open());
}

TEST_CASE(arcade_menu_picks_a_level_and_lists_high_scores) {
    const auto level = room("");
    Session session{world::Explorer(level)};
    const Texts texts;
    Settings settings;
    const std::vector<Language> languages{Language::English};
    const BestTimes best;
    ArcadeScores scores;
    scores.add(ArcadeLevel::Normal, "KAT", 420);
    MenuContext context{texts, session, settings, languages, best, false};
    context.arcadeScores = &scores;

    Menu menu;
    menu.show(Screen::Title);
    press(menu, context, session, {MenuInput::Down, MenuInput::Down, MenuInput::Accept});
    CHECK(menu.screen() == Screen::ArcadeSelect);
    CHECK(menu.lines(context).size() == 5);  // drei Stufen, Highscores, Zurück
    // Highscores: je Stufe eine Überschrift und die Einträge (oder der Hinweis), dann Zurück.
    press(menu, context, session, {MenuInput::Down, MenuInput::Down, MenuInput::Down, MenuInput::Accept});
    CHECK(menu.screen() == Screen::ArcadeScores);
    const auto rows = menu.lines(context);
    CHECK(rows.size() == 3 + 1 + 1 + 1 + 1);  // 3 Überschriften, 2 Hinweise, 1 Eintrag, Zurück
    bool found = false;
    for (const auto& row : rows) {
        found = found || (row.value == "420" && row.label.find("KAT") != std::string::npos);
    }
    CHECK(found);
    press(menu, context, session, {MenuInput::Back});
    CHECK(menu.screen() == Screen::ArcadeSelect);
    // Die dritte Stufe starten.
    CHECK(press(menu, context, session, {MenuInput::Down, MenuInput::Down, MenuInput::Accept}) == Command::PlayArcade);
    CHECK(menu.arcadeLevel() == ArcadeLevel::Hard);
    CHECK(!menu.open());
}

TEST_CASE(spider_comes_closer_when_the_figure_is_near) {
    world::Spider spider;
    spider.home = {0, 0, 0};
    spider.creature.position = {0, 0, 0};
    const Vec3 player{1500, 0, 0};
    float closest = 1.0e9F;
    for (int i = 0; i < 600; ++i) {
        world::moveSpider(spider, &player, 0, static_cast<float>(i) * kStep, kStep);
        const Vec3 at = spider.creature.position;
        CHECK(std::hypot(at.x, at.z) <= 2700.0F);
        closest = std::min(closest, std::hypot(at.x - player.x, at.z - player.z));
    }
    CHECK(closest < 400.0F);
    spider.creature.position = player;
    CHECK(world::spiderTouches(spider, player, 1000.0F));
    CHECK(!world::spiderTouches(spider, {9000, 0, 0}, 1000.0F));
}

TEST_CASE(kicking_spider_knocks_back_and_stuns) {
    world::Spider spider;
    spider.home = {0, 0, 0};
    spider.creature.position = {400, 0, 0};
    CHECK(!world::kickSpider(spider, {0, 0, 0}, {-1, 0, 0}));
    CHECK(world::kickSpider(spider, {0, 0, 0}, {1, 0, 0}));
    CHECK(!world::spiderTouches(spider, {400, 0, 0}, 1000.0F));
    world::moveSpider(spider, nullptr, 0, 0.5F, 0.5F);
    CHECK(spider.creature.position.x > 450.0F);
    CHECK(spider.stunSeconds > 0.0F);
}

TEST_CASE(windups_circle_around_their_place) {
    for (int type = 0; type < 3; ++type) {
        for (int i = 0; i < 100; ++i) {
            const Vec3 offset = world::windupOffset(type, 1, static_cast<float>(i) * 0.3F);
            CHECK(std::hypot(offset.x, offset.z) <= 950.0F);
        }
    }
}

TEST_CASE(tv_antenna_can_be_fixed_once) {
    const auto level = room(generic("aerial", "AI_AERIAL", 3000, 0));
    Session session{world::Explorer(level)};
    CHECK(session.explorer().place(kRoom, {3000, 500, 500}));
    CHECK(!session.explorer().aerialFixed());
    session.use({0, 0, 1});
    CHECK(session.explorer().aerialFixed());
    const auto cues = session.takeCues();
    CHECK(std::ranges::find(cues, Cue::Done) != cues.end());
}

namespace {

// Schrift mit "A", "e", "1" und Leerzeichen, je 10 Pixel breit und 20 hoch.
garfield::formats::CngFont tinyFont() {
    fixtures::Bytes data;
    for (const std::uint16_t code : {std::uint16_t{'A'}, std::uint16_t{'e'}, std::uint16_t{'1'}, std::uint16_t{' '}}) {
        for (const float value : {0.0F, 0.0F, 0.5F, 0.5F}) {
            fixtures::put(data, value);
        }
        fixtures::put(data, std::uint16_t{10});
        fixtures::put(data, std::uint16_t{20});
        fixtures::put(data, code);
        fixtures::put(data, std::uint16_t{0});
    }
    return garfield::formats::CngFont::parse(data);
}

}  // namespace

TEST_CASE(menu_font_falls_back_to_the_plain_letter) {
    const auto font = tinyFont();
    CHECK(font.size() == 4);
    CHECK(font.height() == 20);
    CHECK(font.find(U'\u00E9') == font.find(U'e'));
    CHECK(font.find(U'Z') == nullptr);
}

TEST_CASE(overlay_lays_out_and_wraps_text) {
    const auto font = tinyFont();
    garfield::render::Overlay overlay;
    overlay.text({&font, 3}, "AeA", 100.0F, 5.0F, 40.0F, 0xFFFFFFFF, garfield::render::Align::Right);
    CHECK(overlay.quads().size() == 3);
    CHECK(overlay.quads().front().texture == 3);
    CHECK_NEAR(overlay.quads().back().x + overlay.quads().back().width, 100.0F);
    CHECK_NEAR(overlay.quads().back().height, 40.0F);
    const auto lines = garfield::render::wrapText(font, "AAA eee A", 20.0F, 40.0F);
    CHECK(lines.size() == 3);
}
TEST_CASE(playstation_and_standard_pads_map_to_the_same_actions) {
    // PlayStation: Bit 1 ist Kreuz; sonst ist Bit 0 die untere Taste.
    const auto sony = fromPad(fromJoystick(1U << 1, {0, 0, 0, 0}, -1.0F, true));
    const auto plain = fromPad(fromJoystick(1U << 0, {0, 0, 0, 0}, -1.0F, false));
    CHECK(sony.has(Action::Jump));
    CHECK(sony.has(Action::Accept));
    CHECK(sony.actions == plain.actions);
    const auto pad = fromPad(fromJoystick(0, {0.1F, -1.0F, 0, 0}, 90.0F, false));
    CHECK_NEAR(pad.moveY, 1.0F);  // y der Joystick-Schnittstelle zeigt nach unten
    CHECK(pad.run);
    CHECK(pad.has(Action::Right));
    CHECK(pad.has(Action::Up));
    CHECK_NEAR(fromPad(fromJoystick(0, {0.15F, 0.1F, 0, 0}, -1.0F, false)).moveX, 0.0F);
}

TEST_CASE(held_buttons_press_once_and_directions_repeat) {
    Tracker tracker;
    ControlState state;
    state.press(Action::Accept);
    state.press(Action::Down);
    tracker.update(state, kStep);
    CHECK(tracker.pressed(Action::Accept));
    int downs = 0;
    int accepts = 0;
    for (int i = 0; i < 60; ++i) {
        tracker.update(state, kStep);
        downs += tracker.pressed(Action::Down) ? 1 : 0;
        accepts += tracker.pressed(Action::Accept) ? 1 : 0;
    }
    CHECK(accepts == 0);
    CHECK(downs >= 4);
    tracker.consume();
    CHECK(!tracker.held(Action::Accept));
    tracker.update({}, kStep);
    tracker.update(state, kStep);
    CHECK(tracker.held(Action::Accept));
}
#include "selftest.h"

#include <cmath>
#include <fstream>
#include <string>

#include "game/ui_text.h"

namespace garfield::app {
namespace {

using game::Action;
using game::ControlState;
using game::Screen;
using game::Ui;

constexpr float kFrame = 1.0F / 60.0F;

class Player {
public:
    Player(GameApp& app, std::ofstream& out) : app_(app), out_(out) {}

    bool passed() const { return failures_ == 0; }

    void check(bool ok, const std::string& what) {
        out_ << (ok ? "ok    " : "FAIL  ") << what << '\n';
        failures_ += ok ? 0 : 1;
    }

    bool idle(float seconds, ControlState held = {}, float step = kFrame, bool focused = true) {
        bool running = true;
        for (float done = 0.0F; done < seconds && running; done += step) {
            running = app_.step(held, focused, step);
        }
        return running;
    }

    // Taste drücken und wieder loslassen.
    bool press(Action action, std::optional<Action> with = std::nullopt) {
        ControlState state;
        state.press(action);
        if (with) {
            state.press(*with);
        }
        const bool running = app_.step(state, true, kFrame);
        return running && app_.step({}, true, kFrame);
    }

    // Wählt die Menüzeile mit dieser Beschriftung.
    bool select(Ui label) {
        const std::string wanted(game::uiText(app_.settings().language, label));
        const auto count = app_.menuLines().size();
        for (std::size_t i = 0; i <= count; ++i) {
            for (const auto& line : app_.menuLines()) {
                if (line.selected && line.label == wanted) {
                    return true;
                }
            }
            press(Action::Down);
        }
        check(false, "menu entry '" + wanted + "' not found");
        return false;
    }

    void choose(Ui label) {
        if (select(label)) {
            press(Action::Accept);
        }
    }

private:
    GameApp& app_;
    std::ofstream& out_;
    int failures_ = 0;
};

float distance(const core::Vec3& a, const core::Vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }

void play(GameApp& app, Player& player, const std::filesystem::path& home) {
    const auto position = [&app] { return app.session().explorer().walker().feet; };
    const auto elapsed = [&app] { return app.session().speedrun().elapsed(); };

    const bool videos = app.videoPlaying();
    player.check(videos, "the logo video plays at start");
    player.idle(1.0F);
    player.press(Action::Accept);
    player.check(!app.videoPlaying(), "a video can be skipped");
    player.check(app.screen() == Screen::Languages, "first start asks for the language");
    player.press(Action::Down);
    player.press(Action::Accept);
    player.check(app.screen() == Screen::Title && app.settings().language == game::Language::German,
                 "second language is German, title screen follows");
    player.check(std::filesystem::exists(home / "garfield.cfg"), "language is stored");

    player.choose(Ui::Options);
    player.select(Ui::Speedrun);
    player.press(Action::Right);
    player.check(app.settings().speedrun, "speedrun mode can be switched on");
    player.press(Action::Back, Action::Pause);
    player.check(app.screen() == Screen::Title, "Esc returns from options to the title");

    player.choose(Ui::PuzzleBoards);
    player.press(Action::Accept);
    player.check(app.screen() == Screen::Jigsaw, "a jigsaw board opens from the title");
    player.check(app.jigsawPieces(0) == 48 && app.jigsawPieces(1) == 30 && app.jigsawPieces(2) == 20,
                 "the disc's masks give boards of 48, 30 and 20 pieces");
    player.press(Action::Accept);
    player.check(app.session().board(0).carrying(), "a piece can be picked up from the tray");
    const float before = app.session().board(0).hand().x;
    ControlState right;
    right.press(Action::Right);
    player.idle(0.3F, right);
    player.check(app.session().board(0).hand().x > before + 20.0F, "the hand carries the piece across the board");
    player.press(Action::Accept);
    player.check(app.session().board(0).placed() == 0, "a piece in the wrong place is not accepted");
    player.press(Action::Back, Action::Pause);
    player.check(!app.session().board(0).carrying(), "Esc puts the piece back into the tray");
    player.press(Action::Back, Action::Pause);
    player.press(Action::Back, Action::Pause);
    player.check(app.screen() == Screen::Title, "leaving the jigsaw returns to the title");

    player.choose(Ui::NewGame);
    player.check(app.videoPlaying() == videos, "a new game shows the intro");
    player.idle(2.0F);
    player.press(Action::Accept);
    player.check(app.screen() == Screen::None && app.inGame(), "new game starts");
    player.check(elapsed() < 0.1, "speedrun clock starts at zero");

    const auto start = position();
    ControlState back;
    back.moveY = -1.0F;
    player.idle(1.0F, back);
    player.check(distance(start, position()) > 200.0F, "Garfield walks");
    player.check(std::abs(elapsed() - 1.0) < 0.2, "speedrun clock counts play time");

    player.press(Action::Back, Action::Pause);
    player.check(app.screen() == Screen::Pause, "Esc opens the pause menu");
    const double paused = elapsed();
    const auto resting = position();
    player.idle(2.0F, back);
    player.check(elapsed() == paused && distance(resting, position()) < 1.0F, "pause stops clock and figure");

    player.choose(Ui::Options);
    for (const char* style : {"retro", "original", "hd"}) {
        player.select(Ui::Graphics);
        player.press(Action::Right);
        player.idle(0.1F);
        player.check(app.screen() == Screen::Options, std::string("graphics style ") + style + " renders");
    }
    for (int i = 0; i < 6; ++i) {
        player.select(Ui::Language);
        player.press(Action::Right);
    }
    player.check(app.settings().language == game::Language::German, "all six languages cycle");
    player.press(Action::Back, Action::Pause);
    player.choose(Ui::SaveGame);
    player.check(std::filesystem::exists(home / "garfield.sav"), "saving writes the save game");
    const auto saved = position();
    player.press(Action::Back, Action::Pause);
    player.check(app.screen() == Screen::None, "Esc closes the pause menu");

    ControlState side;
    side.moveX = 1.0F;
    player.idle(1.0F, side);
    player.check(distance(saved, position()) > 100.0F, "Garfield moved away from the saved spot");
    player.press(Action::Load);
    player.check(distance(saved, position()) < 60.0F, "loading restores the position");

    ControlState jump;
    jump.press(Action::Jump);
    const float ground = position().y;
    player.idle(0.2F, jump);
    player.check(position().y > ground + 100.0F, "jumping works");
    player.idle(1.5F);

    player.press(Action::Tasks);
    player.check(app.screen() == Screen::Tasks, "task list opens");
    player.press(Action::Back);
    player.check(app.screen() == Screen::None, "task list closes");

    player.idle(0.1F, {}, kFrame, false);
    player.check(app.screen() == Screen::Pause, "losing the focus pauses");

    player.choose(Ui::MainMenu);
    player.check(app.screen() == Screen::Title && !app.inGame(), "back to the title");
    player.choose(Ui::Continue);
    player.check(app.screen() == Screen::None && distance(saved, position()) < 60.0F, "continue loads the save");

    player.press(Action::Back, Action::Pause);
    player.choose(Ui::Options);
    player.select(Ui::Timer);
    player.press(Action::Right);
    player.check(app.settings().timer == game::HouseTimer::Standard, "the house timer can be shortened");
    player.press(Action::Back, Action::Pause);
    player.press(Action::Back, Action::Pause);
    // 60 Minuten in Viertelsekunden.
    player.idle(3605.0F, {}, 0.25F);
    player.check(app.screen() == Screen::TimeUp, "the house timer runs out after 60 minutes");
    player.press(Action::Accept);
    player.choose(Ui::MainMenu);

    // Das Minispiel: starten, abschießen, mit den Tasten fahren, verlassen.
    player.choose(Ui::Arcade);
    player.check(app.screen() == Screen::ArcadeSelect, "the arcade menu opens");
    player.choose(Ui::ArcadeEasy);
    player.check(app.arcadeRunning(), "choosing a level starts the arcade game");
    ControlState launch;
    launch.press(Action::Accept);
    player.idle(0.1F, launch);
    ControlState steer;
    steer.moveX = 1.0F;
    player.idle(1.0F, steer);
    player.check(app.arcadeRunning(), "the arcade game keeps running");
    player.press(Action::Back);
    player.check(!app.arcadeRunning() && app.screen() == Screen::ArcadeSelect, "Esc leaves the arcade game");
    player.press(Action::Back);
    player.check(app.screen() == Screen::Title, "back to the title after the arcade");

    player.select(Ui::Quit);
    player.check(!player.press(Action::Accept), "quit ends the game");
}

}  // namespace

bool runSelftest(platform::D3dRenderer& renderer, AppOptions options, const std::filesystem::path& report) {
    const auto home = std::filesystem::temp_directory_path() /
                      ("garfield-selftest-" + std::to_string(GetCurrentProcessId()));
    std::filesystem::create_directories(home);
    options.home = home;
    options.language.reset();
    options.mute = true;

    std::ofstream out(report, std::ios::trunc);
    bool passed = false;
    {
        GameApp app(nullptr, renderer, options);
        Player player(app, out);
        play(app, player, home);
        passed = player.passed();
    }
    out << (passed ? "selftest passed\n" : "selftest FAILED\n");
    std::error_code ignored;
    std::filesystem::remove_all(home, ignored);  // nur der eben selbst angelegte Ordner
    return passed;
}

}  // namespace garfield::app

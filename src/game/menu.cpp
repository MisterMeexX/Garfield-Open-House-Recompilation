#include "game/menu.h"

#include <algorithm>

namespace garfield::game {
namespace {

enum class Item {
    Continue,
    NewGame,
    Resume,
    Save,
    Load,
    Tasks,
    Options,
    Jigsaw,
    MainMenu,
    Quit,
    Back,
    Language,
    Timer,
    Speedrun,
    Graphics,
    Music,
    Sound,
    Task,
    Board,
    Result,
    PickLanguage,
    Arcade,
    ArcadeLevel,
    ArcadeScores,
    Score,
    ChestStore,
    ChestTake
};

template <typename Enum>
Enum cycle(Enum value, int step, int count) {
    return static_cast<Enum>((static_cast<int>(value) + step + count) % count);
}

}  // namespace

struct Menu::Entry {
    Item item;
    std::string label;
    std::string value;
    bool enabled = true;
    bool checked = false;
};

void Menu::show(Screen screen) {
    stack_.push_back(screen);
    selected_ = 0;
}

void Menu::back() {
    if (!stack_.empty()) {
        stack_.pop_back();
    }
    selected_ = 0;
}

std::string Menu::title(const MenuContext& context) const {
    const auto language = context.settings.language;
    const auto own = [language](Ui id) { return std::string(uiText(language, id)); };
    switch (screen()) {
        case Screen::Title: return std::string(context.texts.line(0));  // "Garfield™"
        case Screen::Pause: return std::string(context.texts.line(52));
        case Screen::Options: return own(Ui::Options);
        case Screen::Tasks: return own(Ui::Tasks);
        case Screen::JigsawSelect:
        case Screen::Jigsaw: return own(Ui::PuzzleBoards);
        case Screen::Results: return own(Ui::Complete);
        case Screen::TimeUp: return own(Ui::TimeUp);
        case Screen::Languages: return own(Ui::Language);
        case Screen::ArcadeSelect: return own(Ui::Arcade);
        case Screen::ArcadeScores: return own(Ui::ArcadeScores);
        case Screen::Chest: return "Truhe / Lager";
        case Screen::None: break;
    }
    return {};
}

std::vector<Menu::Entry> Menu::entries(const MenuContext& context) const {
    const auto language = context.settings.language;
    const auto own = [language](Ui id) { return std::string(uiText(language, id)); };
    const auto entry = [&own](Item item, Ui label) { return Entry{item, own(label), {}}; };
    const auto onOff = [&own](bool on) { return own(on ? Ui::On : Ui::Off); };
    std::vector<Entry> list;
    switch (screen()) {
        case Screen::Title:
            if (context.hasSave) {
                list.push_back(entry(Item::Continue, Ui::Continue));
            }
            list.push_back(entry(Item::NewGame, Ui::NewGame));
            list.push_back(entry(Item::Jigsaw, Ui::PuzzleBoards));
            list.push_back(entry(Item::Arcade, Ui::Arcade));
            list.push_back(entry(Item::Options, Ui::Options));
            list.push_back(entry(Item::Quit, Ui::Quit));
            break;
        case Screen::Pause:
            list.push_back(entry(Item::Resume, Ui::Resume));
            list.push_back(entry(Item::Tasks, Ui::Tasks));
            list.push_back(entry(Item::Save, Ui::SaveGame));
            list.push_back(entry(Item::Load, Ui::LoadGame));
            list.back().enabled = context.hasSave;
            list.push_back(entry(Item::Options, Ui::Options));
            list.push_back(entry(Item::MainMenu, Ui::MainMenu));
            list.push_back(entry(Item::Quit, Ui::Quit));
            break;
        case Screen::Options: {
            const auto& settings = context.settings;
            list.push_back({Item::Language, own(Ui::Language), std::string(infoOf(settings.language).nativeName)});
            list.push_back({Item::Timer, own(Ui::Timer),
                            own(settings.timer == HouseTimer::Original   ? Ui::TimerOriginal
                                : settings.timer == HouseTimer::Standard ? Ui::TimerStandard
                                : settings.timer == HouseTimer::Long   ? Ui::TimerLong
                                                                       : Ui::TimerOff)});
            list.push_back({Item::Speedrun, own(Ui::Speedrun), onOff(settings.speedrun)});
            list.push_back({Item::Graphics, own(Ui::Graphics),
                            own(settings.graphics == Graphics::Original ? Ui::GraphicsOriginal
                                : settings.graphics == Graphics::Hd     ? Ui::GraphicsHd
                                                                        : Ui::GraphicsRetro)});
            list.push_back({Item::Music, own(Ui::Music), std::to_string(settings.music)});
            list.push_back({Item::Sound, own(Ui::Sound), std::to_string(settings.sound)});
            list.push_back(entry(Item::Back, Ui::Back));
            break;
        }
        case Screen::Tasks:
            for (const auto& task : context.session.tasks()) {
                list.push_back({Item::Task, std::string(context.texts.line(task.textId)), {}, true, task.done});
            }
            list.push_back(entry(Item::Back, Ui::Back));
            break;
        case Screen::JigsawSelect:
            for (std::size_t i = 0; i < kJigsawBoards; ++i) {
                const auto& board = context.session.board(i);
                list.push_back({Item::Board, std::to_string(i + 1) + " (" + std::to_string(board.pieces()) + ")",
                                std::to_string(board.placed()) + "/" + std::to_string(board.pieces()), true,
                                board.solved()});
            }
            list.push_back(entry(Item::Back, Ui::Back));
            break;
        case Screen::Results: {
            const auto& run = context.session.speedrun();
            const auto row = [&](Goal goal, Ui label) {
                const auto split = run.split(goal);
                const auto best = context.best.seconds[static_cast<std::size_t>(goal)];
                std::string value = split ? formatTime(*split) : "--:--.--";
                if (best) {
                    value += "   " + own(Ui::BestTime) + " " + formatTime(*best);
                }
                list.push_back({Item::Result, own(label), value, true, split.has_value()});
            };
            row(Goal::Tasks, Ui::SpeedrunGoalTasks);
            row(Goal::Jigsaw, Ui::SpeedrunGoalPieces);
            row(Goal::Lasagna, Ui::SpeedrunGoalLasagna);
            row(Goal::Everything, Ui::Complete);
            list.push_back(entry(Item::Back, Ui::Back));
            break;
        }
        case Screen::TimeUp:
            list.push_back(entry(Item::NewGame, Ui::NewGame));
            list.push_back(entry(Item::MainMenu, Ui::MainMenu));
            break;
        case Screen::ArcadeSelect:
            list.push_back(entry(Item::ArcadeLevel, Ui::ArcadeEasy));
            list.push_back(entry(Item::ArcadeLevel, Ui::ArcadeNormal));
            list.push_back(entry(Item::ArcadeLevel, Ui::ArcadeHard));
            list.push_back(entry(Item::ArcadeScores, Ui::ArcadeScores));
            list.push_back(entry(Item::Back, Ui::Back));
            break;
        case Screen::ArcadeScores: {
            for (std::size_t level = 0; level < kArcadeLevels; ++level) {
                const auto id = static_cast<ArcadeLevel>(level);
                list.push_back({Item::Score, own(level == 0 ? Ui::ArcadeEasy : level == 1 ? Ui::ArcadeNormal : Ui::ArcadeHard), {}});
                const auto* scores = context.arcadeScores;
                if (scores == nullptr || scores->table(id).empty()) {
                    list.push_back({Item::Score, "  " + own(Ui::ArcadeNoScores), {}});
                    continue;
                }
                int place = 1;
                for (const auto& row : scores->table(id)) {
                    list.push_back({Item::Score, "  " + std::to_string(place++) + ". " + row.name, std::to_string(row.score)});
                }
            }
            list.push_back(entry(Item::Back, Ui::Back));
            break;
        }
        case Screen::Languages:
            for (const auto id : context.languages) {
                list.push_back({Item::PickLanguage, std::string(infoOf(id).nativeName), {}});
            }
            break;
        case Screen::Chest: {
            const auto carried = context.session.explorer().slotItems();
            const auto& chest = context.session.explorer().chest();
            for (const auto& name : carried) {
                list.push_back({Item::ChestStore, "+ " + name, "-> Truhe",
                                chest.size() < world::Explorer::kMaxChest});
            }
            for (const auto& name : chest) {
                list.push_back({Item::ChestTake, "- " + name, "<- Nehmen",
                                carried.size() < world::Explorer::kMaxCarried});
            }
            list.push_back(entry(Item::Save, Ui::SaveGame));
            list.push_back(entry(Item::Back, Ui::Back));
            break;
        }
        case Screen::Jigsaw:
        case Screen::None: break;
    }
    return list;
}

std::vector<MenuLine> Menu::lines(const MenuContext& context) const {
    std::vector<MenuLine> lines;
    const auto list = entries(context);
    const std::size_t selected = list.empty() ? 0 : std::min(selected_, list.size() - 1);
    for (std::size_t i = 0; i < list.size(); ++i) {
        lines.push_back({list[i].label, list[i].value, i == selected, list[i].enabled, list[i].checked});
    }
    return lines;
}

Command Menu::jigsawInput(MenuInput input, Session& session) {
    auto& board = session.board(board_);
    // Die Hand führen die Richtungstasten gehalten (Oberfläche); hier bleiben Blättern, Greifen und Ablegen.
    switch (input) {
        case MenuInput::Up:
        case MenuInput::Down: break;
        case MenuInput::Left:
        case MenuInput::Right:
            if (!board.carrying() && board.tray().size() > 1) {
                board.browse(input == MenuInput::Left ? -1 : 1);
                session.notify(Cue::JigsawBrowse);
            }
            break;
        case MenuInput::Accept:
            if (board.solved()) {
                back();
                break;
            }
            switch (board.accept()) {
                case Drop::Placed: session.notify(Cue::JigsawPlace); break;
                case Drop::Done: session.notify(Cue::JigsawDone); break;
                case Drop::Nothing:
                case Drop::Picked:
                case Drop::Rejected: break;
            }
            break;
        case MenuInput::Back:
            if (!board.giveBack()) {
                back();
            }
            break;
    }
    return Command::None;
}

Command Menu::input(MenuInput input, const MenuContext& context, Session& session) {
    if (screen() == Screen::Jigsaw) {
        return jigsawInput(input, session);
    }
    const auto list = entries(context);
    if (list.empty()) {
        return Command::None;
    }
    selected_ = std::min(selected_, list.size() - 1);
    if (input == MenuInput::Up || input == MenuInput::Down) {
        const std::size_t step = input == MenuInput::Up ? list.size() - 1 : 1;
        do {
            selected_ = (selected_ + step) % list.size();
        } while (!list[selected_].enabled);
        return Command::None;
    }
    if (input == MenuInput::Back) {
        if (screen() == Screen::Title || screen() == Screen::TimeUp || screen() == Screen::Languages) {
            return Command::None;
        }
        if (screen() == Screen::Pause) {
            close();
            return Command::Resume;
        }
        back();
        return Command::None;
    }

    const Item item = list[selected_].item;
    const int step = input == MenuInput::Left ? -1 : 1;
    auto& settings = context.settings;
    switch (item) {
        case Item::Language: {
            const auto& all = context.languages;
            if (all.empty()) {
                return Command::None;
            }
            const auto found = std::ranges::find(all, settings.language);
            const auto index = found == all.end() ? 0 : static_cast<int>(found - all.begin());
            const int count = static_cast<int>(all.size());
            settings.language = all[static_cast<std::size_t>((index + step + count) % count)];
            return Command::SettingsChanged;
        }
        case Item::Timer: settings.timer = cycle(settings.timer, step, 4); return Command::SettingsChanged;
        case Item::Speedrun: settings.speedrun = !settings.speedrun; return Command::SettingsChanged;
        case Item::Graphics: settings.graphics = cycle(settings.graphics, step, 3); return Command::SettingsChanged;
        case Item::Music:
        case Item::Sound: {
            int& volume = item == Item::Music ? settings.music : settings.sound;
            volume = std::clamp(volume + step, 0, kVolumeSteps);
            return Command::SettingsChanged;
        }
        default: break;
    }
    if (input != MenuInput::Accept) {
        return Command::None;
    }
    switch (item) {
        case Item::Continue: close(); return Command::Continue;
        case Item::NewGame: close(); return Command::NewGame;
        case Item::Resume: close(); return Command::Resume;
        case Item::Save: return Command::Save;
        case Item::Load: close(); return Command::Load;
        case Item::Tasks: show(Screen::Tasks); break;
        case Item::Options: show(Screen::Options); break;
        case Item::Jigsaw: show(Screen::JigsawSelect); break;
        case Item::Arcade: show(Screen::ArcadeSelect); break;
        case Item::ArcadeScores: show(Screen::ArcadeScores); break;
        case Item::ArcadeLevel:
            arcadeLevel_ = static_cast<ArcadeLevel>(selected_);
            close();
            return Command::PlayArcade;
        case Item::MainMenu: close(); show(Screen::Title); return Command::ToTitle;
        case Item::Quit: return Command::Quit;
        case Item::Board:
            board_ = selected_;
            show(Screen::Jigsaw);
            break;
        case Item::Back: back(); break;
        case Item::ChestStore: {
            std::size_t slot = 0;
            for (std::size_t i = 0; i < selected_; ++i) {
                slot += list[i].item == Item::ChestStore ? 1 : 0;
            }
            session.storeInChest(slot);
            break;
        }
        case Item::ChestTake: {
            std::size_t idx = 0;
            for (std::size_t i = 0; i < selected_; ++i) {
                idx += list[i].item == Item::ChestTake ? 1 : 0;
            }
            session.takeFromChest(idx);
            break;
        }
        case Item::PickLanguage:
            settings.language = context.languages[selected_];
            close();
            show(Screen::Title);
            return Command::SettingsChanged;
        default: break;
    }
    return Command::None;
}

}  // namespace garfield::game

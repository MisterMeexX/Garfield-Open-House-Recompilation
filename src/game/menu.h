#pragma once

// Menüs ohne Grafik: Welcher Schirm offen ist, welche Zeile gewählt ist und was eine Eingabe
// bewirkt. Die Oberfläche zeichnet nur, was lines() liefert.

#include <optional>
#include <string>
#include <vector>

#include "game/arcade.h"
#include "game/language.h"
#include "game/session.h"
#include "game/settings.h"

namespace garfield::game {

enum class Screen { None, Title, Pause, Options, Tasks, JigsawSelect, Jigsaw, Results, TimeUp, Languages, ArcadeSelect, ArcadeScores, Chest };
enum class MenuInput { Up, Down, Left, Right, Accept, Back };
// Was die Anwendung nach einer Eingabe tun muss.
enum class Command { None, NewGame, Continue, Resume, Save, Load, ToTitle, Quit, SettingsChanged, PlayArcade };

struct MenuLine {
    std::string label;
    std::string value;      // rechts neben dem Eintrag, etwa "An"
    bool selected = false;
    bool enabled = true;
    bool checked = false;   // Aufgabenliste: erledigt
};

struct MenuContext {
    const Texts& texts;
    const Session& session;
    Settings& settings;
    const std::vector<Language>& languages;
    const BestTimes& best;
    bool hasSave = false;
    const ArcadeScores* arcadeScores = nullptr;  // darf fehlen
};

class Menu {
public:
    Screen screen() const { return stack_.empty() ? Screen::None : stack_.back(); }
    bool open() const { return !stack_.empty(); }
    void show(Screen screen);  // legt einen Schirm obenauf
    void close() { stack_.clear(); }

    std::string title(const MenuContext& context) const;
    std::vector<MenuLine> lines(const MenuContext& context) const;
    // `session` wird nur vom Puzzle verändert.
    Command input(MenuInput input, const MenuContext& context, Session& session);

    std::size_t jigsawBoard() const { return board_; }
    // Die Stufe, die im Minispiel-Menü zuletzt gewählt wurde (gültig nach Command::PlayArcade).
    ArcadeLevel arcadeLevel() const { return arcadeLevel_; }
    // Öffnet das Brett am Puzzletisch.
    void showJigsaw(std::size_t board) {
        board_ = board;
        show(Screen::Jigsaw);
    }

private:
    struct Entry;
    std::vector<Entry> entries(const MenuContext& context) const;
    void back();
    Command jigsawInput(MenuInput input, Session& session);

    std::vector<Screen> stack_;
    std::size_t selected_ = 0;
    std::size_t board_ = 0;
    ArcadeLevel arcadeLevel_ = ArcadeLevel::Easy;
};

}  // namespace garfield::game

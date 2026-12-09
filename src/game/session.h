#pragma once

// Eine laufende Partie: die Welt (über Explorer), Haus-Timer, Speedrun-Uhr, Puzzle-Bretter und die
// Zeilen, die gerade gesprochen oder angezeigt werden. Ohne Fenster, Ton und Grafik.

#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "game/jigsaw.h"
#include "game/settings.h"
#include "game/speedrun.h"
#include "game/tasks.h"
#include "game/ui_text.h"
#include "world/explorer.h"

namespace garfield::game {

// Eine Meldung: entweder eine Zeile des Spiels (textId >= 0) oder ein eigener Text.
struct Message {
    int textId = -1;
    Ui ui = Ui::Count;
};

// Was die Oberfläche zu hören geben soll.
enum class Cue { Key, Piece, Item, Delivered, Hit, RaceStart, RaceWon, RaceLost, Vacuum, VacuumStop, Door, Locked, Done, Won, OdieKicked, OdieYelp, OdieBump,
           JigsawBrowse, JigsawPlace, JigsawDone, Flower, Drawer, DrawerClosed, Chest, DoorLatched, Push };

class Session {
public:
    // `fresh` ist der Stand zu Spielbeginn.
    explicit Session(world::Explorer fresh);

    void restart();  // neues Spiel: Welt, Uhren und Bretter zurück
    // Ersetzt den Stand durch den Spielstand; false, wenn er nicht zur Welt passt.
    bool load(std::string_view save);
    std::string save() const;

    world::Explorer& explorer() { return explorer_; }
    const world::Explorer& explorer() const { return explorer_; }

    // Nach jeder Bewegung: Uhren fortschreiben und Ereignisse einsammeln. `playing` ist falsch in
    // Menüs, beim Laden und ohne Fensterfokus; dann steht alles.
    void advance(float seconds, bool playing, BestTimes& best);

    // Die Taste "Benutzen": Gespräch, Tür, Stange, Schublade, Spender, Antenne, Puzzletisch.
    // Rückgabe ist wahr, wenn sich der Puzzletisch öffnen soll.
    bool use(core::Vec3 facing);
    bool takeOpenedChest();
    bool storeInChest(std::size_t slot) { return explorer_.storeInChest(slot); }
    bool takeFromChest(std::size_t index) { return explorer_.takeFromChest(index); }
    bool dropSelected() { return explorer_.dropSelected(); }
    void cycleSlot() { explorer_.cycleSlot(); }
    // Staubsauger, einmal je Bild; held ist die Taste.
    void vacuum(core::Vec3 facing, bool held, float seconds);
    void stopVacuum() { explorer_.stopVacuum(); }

    // Restzeit des Haus-Timers in Sekunden; 0 ohne Limit.
    float timeLeft(const Settings& settings) const;
    bool timeUp(const Settings& settings) const;

    const Speedrun& speedrun() const { return speedrun_; }
    bool bestImproved() const { return bestImproved_; }
    std::vector<Task> tasks() const { return taskList(explorer_, boardsSolved()); }

    // Puzzle-Bretter behalten ihren Stand zwischen zwei Besuchen.
    JigsawBoard& board(std::size_t index) { return boards_.at(index); }
    const JigsawBoard& board(std::size_t index) const { return boards_.at(index); }
    std::size_t boardsSolved() const;

    // Die Zeile, die gerade erscheint, oder nullptr. Neu erschienene liefert takeSpoken() einmal.
    const Message* message() const { return messages_.empty() ? nullptr : &messages_.front(); }
    int takeSpoken();  // Textnummer der neu begonnenen Zeile oder -1
    void say(Message message);
    std::vector<Cue> takeCues();
    void notify(Cue cue) { cues_.push_back(cue); }  // Oberfläche und Menüs melden eigene Töne
    void setOdieTamed(bool tamed) {
        fresh_.setOdieTamed(tamed);
        explorer_.setOdieTamed(tamed);
    }

    // Plätze der Teile aus den Masken des Spiels; bleibt über neue Spiele erhalten.
    void setJigsawLayout(std::size_t board, std::vector<JigsawPoint> targets);
    // Das Brett, das der letzte Gang zum Puzzletisch geöffnet hat.
    std::size_t puzzleBoard() const { return puzzleBoard_; }

private:
    void collectEvents();
    void remarkOnNermal();

    world::Explorer fresh_;
    world::Explorer explorer_;
    std::array<JigsawBoard, kJigsawBoards> boards_;
    std::array<std::vector<JigsawPoint>, kJigsawBoards> layouts_;
    std::size_t puzzleBoard_ = 0;
    void applyLayouts();
    Speedrun speedrun_;
    float played_ = 0.0F;  // Sekunden für den Haus-Timer
    bool bestImproved_ = false;
    bool openedChest_ = false;

    std::deque<Message> messages_;
    float messageSeconds_ = 0.0F;
    int spoken_ = -1;
    std::vector<Cue> cues_;
    std::vector<bool> announced_;
    std::size_t delivered_ = 0;
    bool announcedLasagna_ = false;
    bool announcedEverything_ = false;
    float pushSound_ = 0.0F;      // Sekunden bis zum nächsten Schiebeton
    float odieSpeech_ = 0.0F;     // Sekunden bis Odie wieder einen Spruch bekommt (10 s im Programm)
    float nermalRemark_ = 0.0F;   // Sekunden bis Nermal wieder etwas sagt
    bool nermalNear_ = false;
    std::uint32_t odieRandom_ = 0;
    int nermalLine_ = 0;
    bool announcedTidy_ = false;  // Siegvideo: alle Räume sind aufgeräumt (wie 0x40C0D0)
};

}  // namespace garfield::game

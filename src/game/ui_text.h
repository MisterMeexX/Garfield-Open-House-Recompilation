#pragma once

// Eigene Menü- und HUD-Texte dieses Nachbaus in allen Sprachen der Disc. Was das Spiel selbst
// betextet, kommt dagegen aus dessen Textdateien (language.h).

#include <string_view>

#include "game/language.h"

namespace garfield::game {

enum class Ui {
    Continue,
    NewGame,
    Resume,
    SaveGame,
    LoadGame,
    Options,
    Tasks,
    MainMenu,
    Quit,
    Back,
    Language,
    Timer,
    TimerOriginal,
    TimerStandard,
    TimerLong,
    TimerOff,
    Speedrun,
    Graphics,
    GraphicsOriginal,
    GraphicsHd,
    GraphicsRetro,
    Music,
    Sound,
    On,
    Off,
    Saved,
    Loaded,
    NoSave,
    Keys,
    Pieces,
    Tidied,
    Carrying,
    TimeUp,
    TimeLeft,
    Complete,
    BestTime,
    NewBest,
    SpeedrunGoalTasks,
    SpeedrunGoalPieces,
    SpeedrunGoalLasagna,
    Unlocked,
    Locked,
    HintUse,
    HintVacuum,
    HintTalk,
    Lasagna,
    PuzzleBoards,
    Controls,
    ControlsKeyboard,
    ControlsPad,
    Arcade,
    ArcadeEasy,
    ArcadeNormal,
    ArcadeHard,
    ArcadeScores,
    ArcadeNoScores,
    ArcadeScore,
    ArcadeLives,
    ArcadeEnterName,
    ArcadeKeys,
    ArcadeLaunch,
    ArcadeNewScore,
    Count
};

std::string_view uiText(Language language, Ui id);

}  // namespace garfield::game

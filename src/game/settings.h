#pragma once

// Einstellungen des Spielers als kleine Textdatei, "schlüssel wert" je Zeile.

#include <string>
#include <string_view>

#include "game/language.h"

namespace garfield::game {

enum class HouseTimer { Original, Standard, Long, Off };
enum class Graphics { Original, Hd, Retro };
inline constexpr int kVolumeSteps = 10;

// Sekunden des Haus-Timers; 0 ohne Zeitlimit. "Original" sind die 8 1/2 Stunden aus dem Programm der
// Disc (30600 s, gesetzt bei 0x35A29C); die kürzeren Stufen sind eine Zugabe dieses Nachbaus.
float timerSeconds(HouseTimer timer);

struct Settings {
    Language language = Language::English;
    HouseTimer timer = HouseTimer::Original;
    Graphics graphics = Graphics::Hd;
    bool speedrun = false;
    int music = 7;  // 0 bis kVolumeSteps
    int sound = 8;
};

std::string writeSettings(const Settings& settings);
// Unbekannte oder kaputte Zeilen werden übergangen, damit eine alte Datei nie am Start hindert.
Settings parseSettings(std::string_view text);

}  // namespace garfield::game

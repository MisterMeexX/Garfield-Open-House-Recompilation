#pragma once

// 2-Reiter-PC-Launcher:
//   Reiter 1: Spieldatei-Setup / ISO-Extraktor per Dateidialog (falls extracted/ fehlt)
//   Reiter 2: Optionen & Enhancements (Presets, Timer, Speedrun-Timer, Odie-Modus, Launcher überspringen)
// Kann beim Start übersprungen und im Spiel jederzeit per F1 wiederaufgerufen werden.

#include <windows.h>

#include <filesystem>
#include <optional>

#include "game/settings.h"

namespace garfield::app {

// Liegen in `data` (extracted/DATA) alle Archive, die das Spiel braucht?
bool hasGameData(const std::filesystem::path& data);

// nullopt, wenn der Dialog abgebrochen wurde.
std::optional<std::filesystem::path> askForImage();

// Entpackt DATA (ohne Videos) und das Programm der Disc nach `target`, mit Fortschrittsanzeige.
// false, wenn abgebrochen wurde; wirft bei einer fremden oder beschädigten Disc.
bool extractImage(const std::filesystem::path& image, const std::filesystem::path& target, bool showProgress);

// Lädt/speichert garfield.cfg für den Launcher (gibt Standardwerte zurück, falls die Datei fehlt).
game::Settings loadLauncherSettings(const std::filesystem::path& home);
bool saveLauncherSettings(const std::filesystem::path& home, const game::Settings& settings);

// Zeigt den 2-Reiter-Launcher modal an. Rückgabe: true = Spiel starten / übernehmen, false = abbrechen.
bool showLauncher(HWND parent, const std::filesystem::path& data, const std::filesystem::path& target,
                  game::Settings& settings, bool startOnSetupTab, bool inGame);

}  // namespace garfield::app

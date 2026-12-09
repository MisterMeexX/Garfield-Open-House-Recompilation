#pragma once

// Erster Start: Fehlen die Spieldaten, fragt ein (englischer) Dateidialog nach dem eigenen
// PS2-Abbild und entpackt es neben das Programm. Von uns werden keine Spieldaten mitgeliefert.

#include <filesystem>
#include <optional>

namespace garfield::app {

// Liegen in `data` (extracted/DATA) alle Archive, die das Spiel braucht?
bool hasGameData(const std::filesystem::path& data);

// nullopt, wenn der Dialog abgebrochen wurde.
std::optional<std::filesystem::path> askForImage();

// Entpackt DATA (ohne Videos) und das Programm der Disc nach `target`, mit Fortschrittsanzeige.
// false, wenn abgebrochen wurde; wirft bei einer fremden oder beschädigten Disc.
bool extractImage(const std::filesystem::path& image, const std::filesystem::path& target, bool showProgress);

}  // namespace garfield::app

#pragma once

// Selbsttest: bedient das echte Spiel mit nachgestellten Eingaben, ohne Fenster und ohne die
// Einstellungen oder Spielstände des Spielers anzufassen.

#include <filesystem>

#include "game_app.h"

namespace garfield::app {

// Schreibt das Protokoll nach `report`. true, wenn alle Prüfungen bestanden sind.
bool runSelftest(platform::D3dRenderer& renderer, AppOptions options, const std::filesystem::path& report);

}  // namespace garfield::app

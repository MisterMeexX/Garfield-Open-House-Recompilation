#pragma once

// Zeichnet Spielanzeige, Menüs und Puzzle-Bretter in ein render::Overlay.

#include <optional>
#include <string>

#include "assets.h"
#include "game/menu.h"
#include "game/session.h"
#include "render/overlay.h"

namespace garfield::app {

struct HudContext {
    render::Overlay& overlay;
    Assets& assets;
    const game::Texts& texts;
    const game::Session& session;
    const game::Settings& settings;
    const game::BestTimes& best;
    float width = 0.0F;   // Fenster in Pixeln
    float height = 0.0F;
    float seconds = 0.0F;  // Laufzeit des Programms, für Blinken
    bool backdrop = false;  // keine laufende Partie: eigenes Hintergrundbild statt der Szene
};

// Anzeige während des Spiels. `help` ist die Steuerungszeile oder leer, `notice` eine kurze
// Rückmeldung wie "Gespeichert" oder leer.
void drawPlaying(const HudContext& context, std::string_view help, std::string_view notice);
// Der oberste Menüschirm samt Hintergrund.
void drawMenu(const HudContext& context, const game::Menu& menu, const game::MenuContext& menuContext,
              std::string_view notice);
// Das Minispiel liegt über der Szene des Renderers. `entry` ist die laufende Namenseingabe oder null.
struct ArcadeHud {
    const game::ArcadeGame& game;
    const game::NameEntry* entry = nullptr;
    bool newScore = false;
    std::optional<int> praise;  // Lob nach einem guten Zug, 0 bis 2
};
void drawArcade(const HudContext& context, const ArcadeHud& arcade);
// Bildschirm während des Ladens.
void drawLoading(render::Overlay& overlay, const render::Font& font, std::string_view text, float width,
                 float height);

}  // namespace garfield::app

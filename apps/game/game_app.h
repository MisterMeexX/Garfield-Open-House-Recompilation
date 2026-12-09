#pragma once

// Das Spiel: verbindet Spiellogik (src/game), Laufmodus, Grafik, Ton und Eingaben.

#include <windows.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "arcade_scene.h"
#include "assets.h"
#include "audio.h"
#include "cast.h"
#include "d3d_renderer.h"
#include "formats/speech_archive.h"
#include "game/menu.h"
#include "input.h"
#include "video_player.h"
#include "walk_mode.h"

namespace garfield::app {

struct AppOptions {
    std::filesystem::path data = "extracted/DATA";
    std::filesystem::path home = ".";  // Einstellungen, Spielstand und Bestzeiten
    std::optional<game::Language> language;
    bool mute = false;
    bool videos = true;  // Logo, Intro und Abspann zeigen
};

class GameApp {
public:
    // `window` darf null sein (Bildschirmfoto). Lädt alle Level, das dauert einige Sekunden.
    GameApp(HWND window, platform::D3dRenderer& renderer, const AppOptions& options);

    // Ein Bild: Eingaben lesen, Spiel fortschreiben, zeichnen. false, wenn beendet werden soll.
    bool frame(bool focused, float seconds);
    // Dasselbe mit vorgegebenen Eingaben (Selbsttest).
    bool step(const game::ControlState& input, bool focused, float seconds);
    game::Screen screen() const { return menu_.screen(); }
    std::vector<game::MenuLine> menuLines() { return menu_.lines(menuContext()); }
    const game::Session& session() const { return *session_; }
    const game::Settings& settings() const { return settings_; }
    bool arcadeRunning() const { return arcade_.has_value(); }
    bool inGame() const { return inGame_; }
    bool videoPlaying() const { return video_ != nullptr; }
    // Wie viele Teile die Maske des Bretts ergeben hat (48, 30, 20).
    std::size_t jigsawPieces(std::size_t board) const { return assets_->jigsawArt(board).pieces.size(); }
    void mouseLook(int dx, int dy) { input_.mouseLook(dx, dy); }
    // Öffnet für ein Bildschirmfoto den genannten Schirm ("title", "play", "pause", ...).
    void preview(const std::string& screen);
    // Übernimmt Einstellungen aus dem Launcher (z. B. nach F1) und speichert garfield.cfg.
    void applyLauncherSettings(const game::Settings& updated);

private:
    void handleMenu(float seconds);
    void handlePlay(float seconds);
    void execute(game::Command command);
    void startNewGame();
    bool loadGame();
    void saveGame();
    void applySettings();
    void playCues();
    // Zeigt ein Video aus DATA/FMV über allem; fehlt es, geschieht nichts.
    void playVideo(const char* file, int track);
    void stepVideo(float seconds);
    void drawVideo();
    void updateMusic();
    void startArcade(game::ArcadeLevel level);
    void leaveArcade(bool toScores);
    void stepArcade(float seconds);
    // Lädt die Modelle des Minispiels, falls noch nicht geschehen; false, wenn sie fehlen.
    bool ensureArcadeScene();
    void draw();
    game::MenuContext menuContext();

    HWND window_;
    platform::D3dRenderer& renderer_;
    AppOptions options_;
    formats::PakArchive startup_;
    std::vector<game::Language> languages_;
    game::Settings settings_;
    game::BestTimes best_;
    game::Texts texts_;
    std::optional<game::Language> loadedLanguage_;
    std::optional<formats::SpeechArchive> speech_;

    std::unique_ptr<Assets> assets_;
    std::unique_ptr<world::Character> character_;
    std::unique_ptr<platform::Cast> cast_;
    std::unique_ptr<game::Session> session_;
    std::unique_ptr<platform::WalkMode> walk_;
    std::unique_ptr<platform::Audio> audio_;
    std::unique_ptr<ArcadeScene> arcadeScene_;  // beim ersten Minispiel geladen
    std::vector<ArcadePlacement> arcadeFrame_;  // was das Minispiel gerade zeigt
    bool arcadeShown_ = false;
    std::optional<game::ArcadeGame> arcade_;  // läuft gerade das Minispiel
    std::optional<game::NameEntry> nameEntry_;
    game::ArcadeScores arcadeScores_;
    std::string writtenArcade_;  // zuletzt gesicherte Highscores
    std::optional<int> praise_;  // Lob des letzten Zuges
    float praiseSeconds_ = 0.0F;
    bool arcadeScored_ = false;  // das Ende wurde schon ausgewertet
    render::FlyCamera savedCamera_;

    game::Menu menu_;
    game::Tracker tracker_;
    Input input_;
    render::FlyCamera camera_;
    render::Overlay overlay_;

    std::unique_ptr<platform::VideoPlayer> video_;
    std::optional<std::size_t> videoTexture_;
    bool videoStarted_ = false;  // erst dann laufen Ton und Zeit, das Laden zählt nicht
    float time_ = 0.0F;
    float helpSeconds_ = 0.0F;
    float noticeSeconds_ = 0.0F;
    std::string notice_;
    bool inGame_ = false;  // es gibt eine laufende Partie
    bool resultsShown_ = false;
    std::string writtenBest_;  // zuletzt gesicherte Bestzeiten
    bool quit_ = false;
};

}  // namespace garfield::app

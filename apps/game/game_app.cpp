#include "game_app.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "game/ui_text.h"
#include "hud.h"
#include "world/world.h"

namespace garfield::app {
namespace {

using game::Action;
using game::Command;
using game::MenuInput;
using game::Screen;
using game::Ui;

constexpr int kStartLevel = 3;  // Erdgeschoss
constexpr int kJonLine = 667;   // "Ich bin um 5 Uhr zurück"
constexpr float kLookYaw = 150.0F;  // Grad pro Sekunde bei vollem Ausschlag
constexpr float kLookPitch = 80.0F;
constexpr float kMouseDegrees = 0.25F;
constexpr float kHelpSeconds = 15.0F;
constexpr float kMaxStep = 0.1F;    // längster Schritt der Bewegung
constexpr float kMaxClock = 0.25F;  // längere Aussetzer sind Ladepausen und zählen nicht

// Effektnummern. Menü und Rennen sind aus den Aufrufen im Programm der Disc erschlossen
// (Abspielfunktion 0x357880: Eintrag n der Tonliste ist SFX_(n-10)).
constexpr int kMenuMoveSound = 29;
constexpr int kMenuAcceptSound = 2;
constexpr int kRaceSound = 121;
constexpr int kOdieKickSound = 111;  // Tonliste 121, beim Tritt (0x398670)
constexpr int kOdieYelpSound = 192;  // Tonliste 202
constexpr int kGarfieldBumpedSound = 184;  // Tonliste 194, wenn Odie ihn anrempelt
constexpr int kJigsawBrowseSound = 122;  // Tonliste 132, Teile blättern
constexpr int kJigsawPlaceSound = 135;   // Tonliste 145, Teil eingerastet
constexpr int kJigsawDoneSound = 142;    // Tonliste 152, Brett fertig
constexpr float kHandSpeed = 200.0F;      // Bildpunkte des Bretts je Sekunde
// Töne aus den Klassen des Programms (Tonlistennummer minus 10); die Zuordnung steht jeweils dabei.
constexpr int kDoorSound = 29;        // AI_DOOR, Tonliste 39 beim Öffnen (0x3AF724)
constexpr int kLockedSound = 95;      // AI_LOCKEDDOOR, Tonliste 105 (0x3AE618)
constexpr int kPushSound = 133;      // AI_PUSH, Tonliste 143 bei jedem Schiebeschritt (0x3725A4)
constexpr int kDoorLatchSound = 2;   // AI_DOOR, Tonliste 12 beim Zufallen (0x3AFA1C)
constexpr int kDrawerCloseSound = 18;  // dieselbe Klasse, Tonliste 28 beim Zuschieben (0x396A98)
constexpr int kDrawerSound = 3;       // AI_DRAWER, Tonliste 13 (0x3966B0)
constexpr int kDeliverSound = 135;    // AI_RETURN, Tonliste 145 (0x3A1960): Gegenstand abgelegt
constexpr int kCollectSound = 184;    // AI_COLLECT, Tonliste 194 (0x39F3C0)
constexpr int kPickupSound = 143;     // AI_JIGSAWPIECE und AI_KEY, Tonliste 153 (0x4140C4)
constexpr int kFlowerSound = 134;     // AI_ARLENEFLOWER, Tonliste 144 (0x40E2F0)
constexpr int kArcadeRotateSound = 168;  // Minispiel: Aufruf mit 178 (0x37F5FC), Tonliste minus 10
constexpr int kArcadeLandSound = 153;    // 163 (0x37F87C)
constexpr int kArcadeScoreSound = 159;   // 169 (0x380C1C)
constexpr int kVacuumStartSound = 179;  // Tonliste 189 (0x3629B8): Sauger an
constexpr int kVacuumStopSound = 178;   // Tonliste 188 (0x361230): Sauger aus
constexpr int kVacuumLoopSound = 180;   // Tonliste 190 (0x35EB00): Saugen (191 wäre Blasen)

constexpr const char* kSettingsFile = "garfield.cfg";
constexpr const char* kSaveFile = "garfield.sav";
constexpr const char* kBestFile = "garfield.best";
constexpr const char* kArcadeFile = "garfield.arcade";

std::optional<std::string> readText(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(in), {});
}

// Erst daneben schreiben und dann tauschen, damit ein Absturz nichts halb zurücklässt.
bool writeText(const std::filesystem::path& file, const std::string& text) {
    std::filesystem::path partial = file;
    partial += ".tmp";
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out << text;
        if (!out.flush()) {
            return false;
        }
    }
    std::error_code error;
    std::filesystem::rename(partial, file, error);
    return !error;
}

std::size_t catalogIndex(int level) {
    const auto catalog = world::levelCatalog();
    const auto found = std::ranges::find_if(catalog, [level](const auto& entry) { return entry.id == level; });
    return static_cast<std::size_t>(found - catalog.begin());
}

}  // namespace

GameApp::GameApp(HWND window, platform::D3dRenderer& renderer, const AppOptions& options)
    : window_(window), renderer_(renderer), options_(options),
      startup_(formats::PakArchive::open(options.data / "STARTUP.PAK")),
      languages_(game::availableLanguages(startup_)) {
    if (languages_.empty()) {
        throw std::runtime_error("No language files found in STARTUP.PAK");
    }
    const auto saved = readText(options_.home / kSettingsFile);
    if (saved) {
        settings_ = game::parseSettings(*saved);
    }
    if (options_.language) {
        settings_.language = *options_.language;
    }
    if (std::ranges::find(languages_, settings_.language) == languages_.end()) {
        settings_.language = languages_.front();
    }
    if (const auto arcade = readText(options_.home / kArcadeFile)) {
        arcadeScores_ = game::ArcadeScores::parse(*arcade);
    }
    writtenArcade_ = arcadeScores_.write();
    if (const auto best = readText(options_.home / kBestFile)) {
        best_ = game::parseBestTimes(*best);
    }
    writtenBest_ = game::writeBestTimes(best_);
    assets_ = std::make_unique<Assets>(renderer_, options_.data);

    // Ladebild, bevor die Level gelesen werden.
    render::Overlay loading;
    drawLoading(loading, assets_->font(settings_.language), "Loading...", static_cast<float>(renderer_.width()),
                static_cast<float>(renderer_.height()));
    platform::Frame blank;
    blank.overlay = &loading;
    renderer_.draw(camera_, {}, blank);
    renderer_.present();

    world::World world;
    const auto catalog = world::levelCatalog();
    std::vector<world::DoorCopy> doors;
    for (const auto& entry : catalog) {
        const auto found = world::findDoors(world.load(entry, options_.data));
        doors.insert(doors.end(), found.begin(), found.end());
    }
    for (const auto& entry : catalog) {
        renderer_.addLevel(render::buildLevelGeometry(world.load(entry, options_.data), doors), {1.0F, 1.0F, 1.0F});
    }
    // Garfield liegt in jedem Level-Archiv gleich; genommen wird der aus dem Erdgeschoss.
    character_ = world::Character::load(formats::PakArchive::open(options_.data / "GROUND.PAK"));
    cast_ = std::make_unique<platform::Cast>(*character_, world, options_.data);
    renderer_.setFigureTextures(cast_->textures());

    world::Explorer start(world);
    {
        camera_.position = {-9000.0F, 17000.0F, -23000.0F};
        platform::WalkMode setup(start, *character_);
        if (!setup.enter(camera_, {kStartLevel})) {
            throw std::runtime_error("No starting point found on the ground floor");
        }
    }
    session_ = std::make_unique<game::Session>(start);
    walk_ = std::make_unique<platform::WalkMode>(session_->explorer(), *character_);
    walk_->attach(camera_);

    for (std::size_t board = 0; board < game::kJigsawBoards; ++board) {
        session_->setJigsawLayout(board, assets_->jigsawTargets(board));
    }
    audio_ = std::make_unique<platform::Audio>(options_.data / "AUDIO");
    if (options_.mute) {
        audio_->toggleMute();
    }
    applySettings();
    // Beim allerersten Start zuerst die Sprache wählen.
    if (!saved && !options_.language && languages_.size() > 1) {
        menu_.show(Screen::Languages);
    } else {
        menu_.show(Screen::Title);
    }
    playVideo("HIP.PSS", 0);
}

game::MenuContext GameApp::menuContext() {
    std::error_code ignored;
    game::MenuContext context{texts_,     *session_, settings_,
                              languages_, best_,     std::filesystem::exists(options_.home / kSaveFile, ignored)};
    context.arcadeScores = &arcadeScores_;
    return context;
}

void GameApp::applySettings() {
    if (loadedLanguage_ != settings_.language) {
        loadedLanguage_ = settings_.language;
        texts_ = game::Texts::load(startup_, settings_.language);
        speech_.reset();
        const auto file = options_.data / "AUDIO" / "SPEECH" / game::infoOf(settings_.language).speechFile;
        try {
            speech_ = formats::SpeechArchive::open(file);
        } catch (const std::exception& error) {
            std::fprintf(stderr, "Speech: %s\n", error.what());
        }
    }
    renderer_.setStyle(settings_.graphics == game::Graphics::Hd      ? platform::GraphicsStyle::Hd
                       : settings_.graphics == game::Graphics::Retro ? platform::GraphicsStyle::Retro
                                                                     : platform::GraphicsStyle::Original);
    constexpr float kSteps = static_cast<float>(game::kVolumeSteps);
    audio_->setVolumes(static_cast<float>(settings_.music) / kSteps, static_cast<float>(settings_.sound) / kSteps);
    if (session_) {
        session_->setOdieTamed(settings_.odieTamed);
    }
}

void GameApp::applyLauncherSettings(const game::Settings& updated) {
    settings_.timer = updated.timer;
    settings_.graphics = updated.graphics;
    settings_.speedrun = updated.speedrun;
    settings_.odieTamed = updated.odieTamed;
    settings_.skipLauncher = updated.skipLauncher;
    applySettings();
    writeText(options_.home / kSettingsFile, game::writeSettings(settings_));
}

void GameApp::startNewGame() {
    session_->restart();
    walk_->attach(camera_);
    session_->say({kJonLine});
    inGame_ = true;
    resultsShown_ = false;
    helpSeconds_ = kHelpSeconds;
}

void GameApp::playVideo(const char* file, int track) {
    if (!options_.videos) {
        return;
    }
    audio_->stopLoop();
    video_ = platform::VideoPlayer::open(options_.data / "FMV" / file, track);
    videoStarted_ = false;
}

void GameApp::stepVideo(float seconds) {
    const bool skip = tracker_.pressed(Action::Accept) || tracker_.pressed(Action::Back) ||
                      tracker_.pressed(Action::Pause) || tracker_.pressed(Action::Jump);
    if (!videoStarted_) {
        videoStarted_ = true;
        const auto& streams = video_->streams();
        audio_->soundtrack(streams.samples, streams.sampleRate, streams.channels);
        if (videoTexture_) {
            renderer_.updateOverlayTexture(*videoTexture_, video_->picture());
        } else {
            videoTexture_ = renderer_.addOverlayTexture(video_->picture());
        }
    } else if (video_->advance(seconds)) {
        renderer_.updateOverlayTexture(*videoTexture_, video_->picture());
    }
    drawVideo();
    if (skip || video_->finished()) {
        video_.reset();
        audio_->stopSoundtrack();
        input_.takeMouseLook();
        tracker_.consume();
    }
}

void GameApp::drawVideo() {
    const auto width = static_cast<float>(renderer_.width());
    const auto height = static_cast<float>(renderer_.height());
    const float picture = std::min(width, height * platform::VideoPlayer::kAspect);
    const float tall = picture / platform::VideoPlayer::kAspect;
    overlay_.clear();
    overlay_.rect(0.0F, 0.0F, width, height, render::rgba(0, 0, 0));
    overlay_.image(*videoTexture_, (width - picture) * 0.5F, (height - tall) * 0.5F, picture, tall);
    renderer_.setFigure({});
    platform::Frame frame;
    frame.overlay = &overlay_;
    platform::DrawOptions options;
    options.markers = false;
    renderer_.draw(camera_, options, frame);
}

bool GameApp::loadGame() {
    const auto text = readText(options_.home / kSaveFile);
    const bool loaded = text && session_->load(*text);
    if (loaded) {
        walk_->attach(camera_);
        inGame_ = true;
        resultsShown_ = false;
    }
    notice_ = game::uiText(settings_.language, loaded ? Ui::Loaded : Ui::NoSave);
    noticeSeconds_ = 2.5F;
    return loaded;
}

void GameApp::saveGame() {
    if (inGame_ && writeText(options_.home / kSaveFile, session_->save())) {
        notice_ = game::uiText(settings_.language, Ui::Saved);
        noticeSeconds_ = 2.5F;
    }
}

void GameApp::execute(Command command) {
    switch (command) {
    case Command::NewGame:
        startNewGame();
        if (settings_.language == game::Language::Dutch) {
            playVideo("DUTCH.PSS", 0);
        } else {
            playVideo("INTRO.PSS", game::videoTrack(settings_.language));
        }
        break;
    case Command::Continue:
    case Command::Load:
        if (!loadGame() && !inGame_) {
            menu_.show(Screen::Title);
        }
        break;
    case Command::Save: saveGame(); break;
    case Command::ToTitle: inGame_ = false; break;
    case Command::Quit: quit_ = true; break;
    case Command::PlayArcade: startArcade(menu_.arcadeLevel()); break;
    case Command::SettingsChanged:
        applySettings();
        writeText(options_.home / kSettingsFile, game::writeSettings(settings_));
        break;
    case Command::Resume:
    case Command::None: break;
    }
}

void GameApp::handleMenu(float seconds) {
    static constexpr std::array<std::pair<Action, MenuInput>, 6> kInputs{{{Action::Up, MenuInput::Up},
                                                                          {Action::Down, MenuInput::Down},
                                                                          {Action::Left, MenuInput::Left},
                                                                          {Action::Right, MenuInput::Right},
                                                                          {Action::Accept, MenuInput::Accept},
                                                                          {Action::Back, MenuInput::Back}}};
    // Start schließt das Pausenmenü wieder (Esc meldet zugleich "zurück", das erledigt das schon).
    if (tracker_.pressed(Action::Pause) && !tracker_.pressed(Action::Back) && menu_.screen() == Screen::Pause) {
        menu_.close();
    }
    for (const auto& [action, input] : kInputs) {
        if (!menu_.open() || !tracker_.pressed(action)) {
            continue;
        }
        const bool move = action != Action::Accept && action != Action::Back;
        // Im Puzzle gehören die Töne zum Spiel selbst (Cue::Jigsaw...).
        if (menu_.screen() != Screen::Jigsaw) {
            audio_->effect(move ? kMenuMoveSound : kMenuAcceptSound);
        }
        const auto context = menuContext();
        execute(menu_.input(input, context, *session_));
        break;  // eine Eingabe je Bild
    }
    if (menu_.screen() == Screen::Jigsaw) {
        // Die Hand folgt den gehaltenen Richtungstasten (Pfeile, WASD, Stick oder Steuerkreuz).
        auto& board = session_->board(menu_.jigsawBoard());
        const float dx = (tracker_.held(Action::Right) ? 1.0F : 0.0F) - (tracker_.held(Action::Left) ? 1.0F : 0.0F);
        const float dy = (tracker_.held(Action::Down) ? 1.0F : 0.0F) - (tracker_.held(Action::Up) ? 1.0F : 0.0F);
        board.moveHand(dx * kHandSpeed * seconds, dy * kHandSpeed * seconds);
    }
    if (!menu_.open()) {
        tracker_.consume();  // dieselbe Taste soll im Spiel nicht gleich springen
    }
}

void GameApp::handlePlay(float seconds) {
    if (tracker_.pressed(Action::Pause)) {
        menu_.show(Screen::Pause);
        return;
    }
    if (tracker_.pressed(Action::Tasks)) {
        menu_.show(Screen::Tasks);
        return;
    }
    if (tracker_.pressed(Action::Save)) {
        saveGame();
    }
    if (tracker_.pressed(Action::Load)) {
        loadGame();
        return;
    }
    if (tracker_.pressed(Action::View)) {
        walk_->toggleView(camera_);
    }

    const auto& state = tracker_.state();
    const POINT mouse = input_.takeMouseLook();
    const float yaw = -state.lookX * kLookYaw * seconds - kMouseDegrees * static_cast<float>(mouse.x);
    float pitch = state.lookY * kLookPitch * seconds - kMouseDegrees * static_cast<float>(mouse.y);
    const float low = walk_->thirdPerson() ? -55.0F : -85.0F;
    const float high = walk_->thirdPerson() ? 25.0F : 85.0F;
    pitch = std::clamp(camera_.pitchDegrees() + pitch, low, high) - camera_.pitchDegrees();
    camera_.rotate(yaw, pitch);

    if (tracker_.pressed(Action::Use)) {
        if (session_->use(walk_->facing(camera_))) {
            menu_.showJigsaw(session_->puzzleBoard());
            return;
        }
        if (session_->takeOpenedChest()) {
            menu_.show(Screen::Chest);
            return;
        }
    }
    if (tracker_.pressed(Action::Drop)) {
        session_->dropSelected();
    }
    if (tracker_.pressed(Action::CycleSlot)) {
        session_->cycleSlot();
    }
    session_->vacuum(walk_->facing(camera_), tracker_.held(Action::Vacuum), std::min(seconds, kMaxStep));

    platform::WalkInput input{state.moveY, state.moveX, state.run, tracker_.held(Action::Jump)};
    const auto& race = session_->explorer().race();
    if (race && race->state() == world::Race::State::Countdown) {
        input = {};
    }
    walk_->update(camera_, input, std::min(seconds, kMaxStep));
}

void GameApp::playCues() {
    for (const auto cue : session_->takeCues()) {
        // Welcher Jingle im Spiel wozu gehört, ist nicht bekannt; diese Wahl ist unsere.
        switch (cue) {
        case game::Cue::Key:
            audio_->jingle("JINGLE1.VAG");
            audio_->effect(kPickupSound);
            break;
        case game::Cue::Item: audio_->effect(kCollectSound); break;
        case game::Cue::Piece: audio_->effect(kPickupSound); break;
        case game::Cue::Flower: audio_->effect(kFlowerSound); break;
        case game::Cue::Delivered: audio_->effect(kDeliverSound); break;
        case game::Cue::Drawer: audio_->effect(kDrawerSound); break;
        case game::Cue::Push: audio_->effect(kPushSound); break;
        case game::Cue::DoorLatched: audio_->effect(kDoorLatchSound); break;
        case game::Cue::DrawerClosed: audio_->effect(kDrawerCloseSound); break;
        case game::Cue::Chest: audio_->effect(kDoorSound); break;  // die Truhe teilt sich den Ton 39 mit den Türen
        case game::Cue::RaceStart: audio_->jingle("JINGLE5.VAG"); break;
        case game::Cue::Done: audio_->jingle("JINGLE6.VAG"); break;
        case game::Cue::RaceWon:
            audio_->jingle("JINGLE6.VAG");
            audio_->effect(kRaceSound);
            break;
        case game::Cue::RaceLost: audio_->jingle("JINGLE7.VAG"); break;
        case game::Cue::Door:
            walk_->playUse();
            audio_->effect(kDoorSound);
            break;
        case game::Cue::Won: playVideo("WON.PSS", game::videoTrack(settings_.language)); break;
        case game::Cue::Vacuum: audio_->effect(kVacuumStartSound); break;
        case game::Cue::VacuumStop: audio_->effect(kVacuumStopSound); break;
        case game::Cue::OdieKicked: audio_->effect(kOdieKickSound); break;
        case game::Cue::OdieYelp: audio_->effect(kOdieYelpSound); break;
        case game::Cue::OdieBump: audio_->effect(kGarfieldBumpedSound); break;
        case game::Cue::JigsawBrowse: audio_->effect(kJigsawBrowseSound); break;
        case game::Cue::JigsawPlace: audio_->effect(kJigsawPlaceSound); break;
        case game::Cue::JigsawDone: audio_->effect(kJigsawDoneSound); break;
        case game::Cue::Locked: audio_->effect(kLockedSound); break;
        case game::Cue::Hit: break;
        }
    }
    const int spoken = session_->takeSpoken();
    if (spoken >= 0 && speech_) {
        const auto name = texts_.speech(spoken);
        if (!name.empty() && speech_->contains(name)) {
            audio_->speak(speech_->load(name));
        }
    }
}

void GameApp::updateMusic() {
    const auto screen = menu_.screen();
    if (screen == Screen::Title || screen == Screen::Languages) {
        audio_->music("MENU.VAG");
    } else if (screen == Screen::Jigsaw || screen == Screen::JigsawSelect) {
        audio_->music("PUZZLE.VAG");
    } else {
        const auto music = platform::musicOf(session_->explorer().level());
        // Räume ohne eigene Musik behalten die bisherige, aber nicht die des Menüs.
        audio_->music(music.empty() ? "GF.VAG" : music);
    }
}

void GameApp::startArcade(game::ArcadeLevel level) {
    if (!ensureArcadeScene()) {
        notice_ = "VIDGAME.PAK";
        noticeSeconds_ = 3.0F;
        menu_.show(Screen::Title);
        return;
    }
    arcade_.emplace(level, static_cast<std::uint32_t>(time_ * 1000.0F) + 12345U);
    nameEntry_.reset();
    arcadeScored_ = false;
    arcadeShown_ = true;
    savedCamera_ = camera_;
    audio_->stopLoop();
}

void GameApp::leaveArcade(bool toScores) {
    arcade_.reset();
    nameEntry_.reset();
    arcadeShown_ = false;
    camera_ = savedCamera_;
    menu_.close();
    menu_.show(Screen::Title);
    menu_.show(Screen::ArcadeSelect);
    if (toScores) {
        menu_.show(Screen::ArcadeScores);
    }
}

void GameApp::stepArcade(float seconds) {
    auto& game = *arcade_;
    // Namenseingabe nach dem Ende, wenn das Ergebnis in die Liste kommt.
    if (nameEntry_) {
        auto& entry = *nameEntry_;
        if (tracker_.pressed(Action::Up) || tracker_.pressed(Action::Right)) {
            entry.next();
            audio_->effect(kMenuMoveSound);
        }
        if (tracker_.pressed(Action::Down) || tracker_.pressed(Action::Left)) {
            entry.previous();
            audio_->effect(kMenuMoveSound);
        }
        if (tracker_.pressed(Action::Back)) {
            entry.erase();
        }
        if (tracker_.pressed(Action::Accept) || tracker_.pressed(Action::Jump)) {
            entry.confirm();
            audio_->effect(kMenuAcceptSound);
            if (entry.done()) {
                arcadeScores_.add(game.level(), entry.name(), game.score());
                if (std::string text = arcadeScores_.write();
                    text != writtenArcade_ && writeText(options_.home / kArcadeFile, text)) {
                    writtenArcade_ = std::move(text);
                }
                leaveArcade(true);
            }
        }
        return;
    }
    if (game.phase() == game::ArcadePhase::Over) {
        if (!arcadeScored_) {
            arcadeScored_ = true;
            audio_->jingle("JINGLE7.VAG");
            if (arcadeScores_.qualifies(game.level(), game.score())) {
                nameEntry_.emplace();
                return;
            }
        }
        if (tracker_.pressed(Action::Accept) || tracker_.pressed(Action::Back) || tracker_.pressed(Action::Jump)) {
            leaveArcade(false);
        }
        return;
    }
    if (tracker_.pressed(Action::Back) || tracker_.pressed(Action::Pause)) {
        leaveArcade(false);
        return;
    }
    const int move = (tracker_.pressed(Action::Right) ? 1 : 0) - (tracker_.pressed(Action::Left) ? 1 : 0);
    const bool rotate = tracker_.pressed(Action::Up) || tracker_.pressed(Action::Jump);
    const bool fast = tracker_.held(Action::Down);
    for (const auto event : game.update(std::min(seconds, kMaxStep), move, rotate, fast)) {
        // Die Töne 178, 163 und 169 ruft das Programm im Minispiel auf (Tonliste minus 10).
        switch (event) {
        case game::ArcadeEvent::Rotated: audio_->effect(kArcadeRotateSound); break;
        case game::ArcadeEvent::Landed: audio_->effect(kArcadeLandSound); break;
        case game::ArcadeEvent::Scored: audio_->effect(kArcadeScoreSound); break;
        case game::ArcadeEvent::Praise: praise_ = game.takePraise(); praiseSeconds_ = 2.0F; break;
        case game::ArcadeEvent::GameOver: break;
        }
    }
    praiseSeconds_ = std::max(0.0F, praiseSeconds_ - seconds);
}
bool GameApp::ensureArcadeScene() {
    if (arcadeScene_) {
        return true;
    }
    try {
        arcadeScene_ = std::make_unique<ArcadeScene>(options_.data / "VIDGAME.PAK");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Minispiel: %s\n", error.what());
        return false;
    }
    // Die Texturen der Szene folgen denen der Figuren.
    const auto figures = cast_->textures();
    std::vector<const formats::RwTexture*> textures(figures.begin(), figures.end());
    arcadeScene_->setTextureBase(textures.size());
    const auto more = arcadeScene_->textures();
    textures.insert(textures.end(), more.begin(), more.end());
    renderer_.setFigureTextures(textures);
    return true;
}

void GameApp::draw() {
    const auto screen = menu_.screen();
    const bool scene = !arcadeShown_ && screen != Screen::Title && screen != Screen::Languages && screen != Screen::Jigsaw &&
                       !(screen != Screen::None && !inGame_);

    std::vector<char> shown(world::levelCatalog().size(), 0);
    if (scene) {
        for (const int level : walk_->levelsInSight()) {
            shown.at(catalogIndex(level)) = 1;
        }
    }
    std::array<bool, 32> visible{};
    for (std::size_t i = 0; i < shown.size() && i < visible.size(); ++i) {
        visible[i] = shown[i] != 0;
    }

    platform::Frame frame;
    frame.visible = std::span<const bool>(visible.data(), shown.size());
    const auto& explorer = session_->explorer();
    if (scene) {
        for (const auto& entry : world::levelCatalog()) {
            frame.state.push_back({walk_->doorPoses(entry.id), walk_->gonePickups(entry.id),
                                   walk_->filledReturns(entry.id), walk_->movableOffsets(entry.id),
                                   walk_->pickupOffsets(entry.id), walk_->ballOffsets(entry.id),
                                   walk_->decorAngles(entry.id, time_)});
        }
        frame.shadows = platform::ShadowArea{catalogIndex(explorer.level()), explorer.walker().feet};
        auto figure = cast_->frame(walk_->figure(), explorer, time_, [&visible](int level) {
            return visible.at(catalogIndex(level));
        });
        if (explorer.suction() > 0.0F) {
            const core::Vec3 dir = walk_->facing(camera_);
            const float len = std::hypot(dir.x, dir.z);
            const core::Vec3 fwd = len > 0.0F ? core::Vec3{dir.x / len, 0.0F, dir.z / len} : core::Vec3{0.0F, 0.0F, 1.0F};
            const core::Vec3 right{-fwd.z, 0.0F, fwd.x};
            const core::Vec3 nozzle = explorer.walker().feet + core::Vec3{0.0F, 420.0F, 0.0F} + fwd * 220.0F;
            const std::size_t base = figure.vertices.size();
            for (int p = 0; p < 6; ++p) {
                const float phase = std::fmod(time_ * 2.4F + static_cast<float>(p) / 6.0F, 1.0F);
                const float dist = (1.0F - phase) * 900.0F;
                const float spread = (1.0F - phase) * 260.0F;
                const float angle = static_cast<float>(p) * 1.047F + time_ * 5.0F;
                const core::Vec3 c = nozzle + fwd * dist + right * (std::cos(angle) * spread) +
                                     core::Vec3{0.0F, std::sin(angle) * spread * 0.5F, 0.0F};
                figure.vertices.push_back({c + core::Vec3{0.0F, 18.0F, 0.0F}, 0xCCFFFFFF, 0.0F, 0.0F});
                figure.vertices.push_back({c + right * 18.0F - core::Vec3{0.0F, 12.0F, 0.0F}, 0x80B0E8FF, 0.0F, 0.0F});
                figure.vertices.push_back({c - right * 18.0F - core::Vec3{0.0F, 12.0F, 0.0F}, 0x80B0E8FF, 0.0F, 0.0F});
            }
            figure.batches.push_back({world::kNoTexture, base, figure.vertices.size() - base});
        }
        renderer_.setFigure(std::move(figure));
    } else if (arcadeShown_ && arcadeScene_) {
        if (arcade_) {
            arcadeFrame_ = arcadeScene_->placements(*arcade_, time_);
            camera_.position = ArcadeScene::cameraPosition();
            camera_.rotate(180.0F - camera_.yawDegrees(), -camera_.pitchDegrees());
        }
        renderer_.setFigure(arcadeScene_->build(arcadeFrame_));
    } else {
        renderer_.setFigure({});
    }

    overlay_.clear();
    const HudContext hud{overlay_,
                         *assets_,
                         texts_,
                         *session_,
                         settings_,
                         best_,
                         static_cast<float>(renderer_.width()),
                         static_cast<float>(renderer_.height()),
                         time_,
                         !inGame_};
    const std::string_view notice = noticeSeconds_ > 0.0F ? std::string_view(notice_) : std::string_view{};
    if (arcade_) {
        drawArcade(hud, {*arcade_, nameEntry_ ? &*nameEntry_ : nullptr, arcade_->score() > 0,
                         praiseSeconds_ > 0.0F ? praise_ : std::nullopt});
    } else if (menu_.open()) {
        drawMenu(hud, menu_, menuContext(), notice);
    } else {
        const auto help = helpSeconds_ > 0.0F
                              ? game::uiText(settings_.language,
                                             input_.usingPad() ? Ui::ControlsPad : Ui::ControlsKeyboard)
                              : std::string_view{};
        drawPlaying(hud, help, notice);
    }
    frame.overlay = &overlay_;
    platform::DrawOptions options;
    options.markers = false;
    renderer_.draw(camera_, options, frame);
}

bool GameApp::frame(bool focused, float seconds) {
    return step(input_.poll(focused, seconds), focused, seconds);
}

bool GameApp::step(const game::ControlState& input, bool focused, float seconds) {
    time_ += std::min(seconds, kMaxStep);
    tracker_.update(input, seconds);
    if (video_) {
        stepVideo(std::min(seconds, 1.0F));
        return true;
    }
    if (arcade_) {
        if (focused) {
            input_.takeMouseLook();
            stepArcade(seconds);
        }
        if (arcade_) {
            audio_->music("VIDEO.VAG");
        } else {
            updateMusic();
        }
        noticeSeconds_ = std::max(0.0F, noticeSeconds_ - seconds);
        draw();
        return !quit_;
    }
    // Ohne Fokus pausiert eine laufende Partie.
    if (!focused && inGame_ && !menu_.open()) {
        menu_.show(Screen::Pause);
    }
    const bool playing = focused && !menu_.open() && inGame_ && !session_->timeUp(settings_);
    if (menu_.open()) {
        input_.takeMouseLook();
        handleMenu(seconds);
    } else if (playing) {
        handlePlay(seconds);
    }
    if (quit_) {
        return false;
    }

    session_->advance(std::min(seconds, kMaxClock), playing && !menu_.open(), best_);
    if (playing) {
        helpSeconds_ = std::max(0.0F, helpSeconds_ - seconds);
    }
    noticeSeconds_ = std::max(0.0F, noticeSeconds_ - seconds);
    playCues();
    // Das Sauggeräusch läuft, solange der Sauger läuft.
    if (playing && !menu_.open() && !video_ && session_->explorer().suction() > 0.0F) {
        audio_->loop(kVacuumLoopSound);
    } else {
        audio_->stopLoop();
        if (!playing || menu_.open() || video_) {
            session_->stopVacuum();
        }
    }

    if (inGame_ && !menu_.open()) {
        if (settings_.speedrun && session_->speedrun().finished() && !resultsShown_) {
            resultsShown_ = true;
            menu_.show(Screen::Results);
        } else if (session_->timeUp(settings_)) {
            menu_.show(Screen::TimeUp);
            playVideo("LOSE.PSS", game::videoTrack(settings_.language));
        }
    }
    // Bestzeiten sofort sichern.
    if (std::string best = game::writeBestTimes(best_);
        best != writtenBest_ && writeText(options_.home / kBestFile, best)) {
        writtenBest_ = std::move(best);
    }

    updateMusic();
    draw();
    return true;
}

void GameApp::preview(const std::string& screen) {
    menu_.close();
    if (screen == "title") {
        menu_.show(Screen::Title);
        draw();
        return;
    }
    if (screen == "languages") {
        menu_.show(Screen::Languages);
        draw();
        return;
    }
    if (screen.rfind("video", 0) == 0) {
        // `video` zeigt das Logo, `video:intro` das Intro, nach rund vier Sekunden Film.
        if (screen == "video:intro") {
            playVideo("INTRO.PSS", game::videoTrack(settings_.language));
        }
        if (video_) {
            for (int i = 0; i < 40 && video_; ++i) {
                step({}, true, 0.1F);
            }
        }
        return;
    }
    if (screen == "arcade" || screen == "arcadeend") {
        // Ein paar Sekunden Spiel mit einem Schläger, der dem Ball folgt.
        startArcade(game::ArcadeLevel::Normal);
        auto& game = *arcade_;
        // Ein paar Stapel fallen lassen, damit Würfel im Brunnen liegen.
        for (int stack = 0; stack < 7; ++stack) {
            game.update(0.02F, stack % 3 - 1, stack % 2 == 1, false);
            for (int i = 0; i < 50 * 20 && game.hasStack() && stack < 6; ++i) {
                game.update(0.02F, 0, false, true);
            }
            if (game.phase() == game::ArcadePhase::Clearing) {
                for (int i = 0; i < 50 * 10 && game.phase() == game::ArcadePhase::Clearing; ++i) {
                    game.update(0.02F, 0, false, false);
                }
            }
        }
        game.update(0.3F, 0, false, false);        if (screen == "arcadeend") {
            nameEntry_.emplace();
            nameEntry_->confirm();
            nameEntry_->next();
            arcadeScored_ = true;
        }
        draw();
        return;
    }
    if (screen == "arcadescores") {
        arcadeScores_.add(game::ArcadeLevel::Easy, "GAR", 1260);
        arcadeScores_.add(game::ArcadeLevel::Easy, "ODI", 840);
        arcadeScores_.add(game::ArcadeLevel::Hard, "JON", 2100);
        menu_.show(Screen::ArcadeScores);
        draw();
        return;
    }
    if (screen == "arcademodels" && ensureArcadeScene()) {
        // Alle Modelle nebeneinander, jedes auf gleiche Größe gebracht.
        arcadeFrame_.clear();
        for (std::size_t i = 0; i < static_cast<std::size_t>(ArcadeModel::Count); ++i) {
            const auto model = static_cast<ArcadeModel>(i);
            if (!arcadeScene_->has(model)) {
                continue;
            }
            const auto box = arcadeScene_->bounds(model);
            const float size = std::max({box.halfExtent.x, box.halfExtent.y, box.halfExtent.z}) * 2.0F;
            const float scale = size > 0.0F ? 100.0F / size : 1.0F;
            core::Frame frame{{scale, 0, 0}, {0, scale, 0}, {0, 0, scale}, {}};
            frame.position = {(static_cast<float>(i % 8) - 3.5F) * 130.0F - box.center.x * scale,
                              (1.0F - static_cast<float>(i / 8)) * 130.0F - box.center.y * scale, -box.center.z * scale};
            arcadeFrame_.push_back({model, frame});
        }
        arcadeShown_ = true;
        camera_.position = {0.0F, 0.0F, 700.0F};
        camera_.rotate(180.0F - camera_.yawDegrees(), -camera_.pitchDegrees());
        draw();
        return;
    }
    startNewGame();
    session_->advance(0.016F, true, best_);
    if (screen == "pause") {
        menu_.show(Screen::Pause);
    } else if (screen == "options") {
        menu_.show(Screen::Options);
    } else if (screen == "tasks") {
        menu_.show(Screen::Tasks);
    } else if (screen == "results") {
        menu_.show(Screen::Results);
    } else if (screen == "jigsaw") {
        // Brett 1 mit der Hälfte der Teile gelegt, das nächste in der Hand.
        menu_.showJigsaw(0);
        auto& board = session_->board(0);
        for (int i = 0; i < board.pieces() / 2; ++i) {
            const auto target = board.target(*board.current());
            board.accept();
            board.moveHand(target.x - board.hand().x, target.y - board.hand().y);
            board.accept();
        }
        board.accept();
    } else if (screen == "speedrun") {
        settings_.speedrun = true;
        settings_.timer = game::HouseTimer::Standard;
    }
    draw();
}

}  // namespace garfield::app

// 3D-Betrachter für die Level des Spiels. Liest die Original-Archive aus extracted/DATA.
//
// Aufruf: garfield_viewer [Optionen]
//   --data <Ordner>        Standard: extracted/DATA
//   --levels 3,4           sichtbare Level-IDs (Standard: 3,4)
//   --cut <Höhe>           alles oberhalb dieser Y-Koordinate ausblenden
//   --pose x,y,z,yaw,pitch Startposition der Kamera
//   --collision            Kollisionsmesh anzeigen
//   --no-models            Objektmodelle ausblenden
//   --baked                nur gebackene Beleuchtung, ohne Texturen
//   --tinted               Levelfarben statt Texturen
//   --walk                 im Laufmodus starten (mit Kollision)
//   --style original|hd|retro  Grafikstil (Standard: original)
//   --unlocked             alle Türen sind aufgeschlossen
//   --first-person         beim Laufen aus den Augen der Figur schauen (sonst: von hinten)
//   --clock <Sekunden>     feste Spielzeit für die Dekoration (Uhrzeiger), sonst Echtzeit
//   --mute                 ohne Ton starten
//   --load <a.sav>         diesen Spielstand beim Start laden
//   --screenshot <a.bmp>   ein Bild ohne Fenster rendern und beenden

#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "audio.h"
#include "cast.h"
#include "d3d_renderer.h"
#include "inventory_icons.h"
#include "walk_mode.h"

#include "core/file.h"
#include "world/world.h"

namespace {

// Laufzeit für die Dekoration; klein gehalten, damit die Gleitkommazahl genau bleibt.
float gClockOverride = -1.0F;  // --clock <Sekunden>: feste Zeit für die Uhrzeiger

float decorClock() {
    if (gClockOverride >= 0.0F) {
        return gClockOverride;
    }
    const auto since = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<float>(std::fmod(std::chrono::duration<double>(since).count(), 36000.0));
}

using garfield::render::FlyCamera;
using garfield::platform::Audio;
using garfield::platform::ColorMode;
using garfield::platform::D3dRenderer;
using garfield::platform::DrawOptions;
using garfield::platform::WalkInput;
using garfield::platform::WalkMode;
using garfield::world::PickupKind;

constexpr std::size_t kLevelCount = 8;
constexpr float kSpeed = 6000.0F;  // Einheiten pro Sekunde
constexpr float kCutStep = 250.0F;
constexpr float kNoCut = 1.0e9F;

constexpr std::array<std::array<float, 3>, kLevelCount> kTints{{{0.55F, 0.45F, 0.75F},
                                                                {0.85F, 0.65F, 0.40F},
                                                                {0.40F, 0.65F, 0.85F},
                                                                {0.80F, 0.45F, 0.45F},
                                                                {0.45F, 0.70F, 0.40F},
                                                                {0.65F, 0.65F, 0.65F},
                                                                {0.85F, 0.80F, 0.40F},
                                                                {0.40F, 0.75F, 0.70F}}};

struct Settings {
    std::filesystem::path data = "extracted/DATA";
    std::optional<std::filesystem::path> screenshot;
    std::array<bool, kLevelCount> visible{};
    DrawOptions draw;
    FlyCamera camera;
    bool walk = false;
    bool unlocked = false;
    bool firstPerson = false;
    bool mute = false;
    std::optional<std::filesystem::path> load;
    garfield::platform::GraphicsStyle style = garfield::platform::GraphicsStyle::Original;
};

struct App {
    Settings settings;
    D3dRenderer* renderer = nullptr;
    WalkMode* walk = nullptr;
    Audio* audio = nullptr;
    bool looking = false;
    POINT lastMouse{};
    std::string message;  // letzte Meldung, steht in der Titelzeile
};

std::vector<float> numberList(std::string_view text, std::size_t expected = 0) {
    std::vector<float> values;
    const std::string copy(text);
    const char* position = copy.c_str();
    while (*position) {
        char* end = nullptr;
        values.push_back(std::strtof(position, &end));
        if (end == position || (*end && *end != ',')) {
            throw std::runtime_error("ungültige Zahlenliste: " + copy);
        }
        position = *end ? end + 1 : end;
    }
    if (expected != 0 && values.size() != expected) {
        throw std::runtime_error("falsche Anzahl Werte: " + copy);
    }
    return values;
}

Settings parseArguments(int argc, char** argv) {
    Settings settings;
    // Standardansicht: schräg von oben auf das Haus.
    settings.camera.position = {-9000.0F, 17000.0F, -23000.0F};
    settings.camera.rotate(0.0F, -38.0F);
    std::vector<float> levels{3, 4};

    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        const auto value = [&]() -> std::string_view {
            if (i + 1 >= argc) {
                throw std::runtime_error("Wert fehlt für " + std::string(option));
            }
            return argv[++i];
        };
        if (option == "--data") {
            settings.data = value();
        } else if (option == "--screenshot") {
            settings.screenshot = value();
        } else if (option == "--levels") {
            levels = numberList(value());
        } else if (option == "--cut") {
            settings.draw.cutHeight = numberList(value(), 1)[0];
        } else if (option == "--pose") {
            const auto pose = numberList(value(), 5);
            settings.camera = FlyCamera{};
            settings.camera.position = {pose[0], pose[1], pose[2]};
            settings.camera.rotate(pose[3], pose[4]);
        } else if (option == "--collision") {
            settings.draw.collision = true;
        } else if (option == "--no-models") {
            settings.draw.models = false;
        } else if (option == "--baked") {
            settings.draw.colors = ColorMode::Baked;
        } else if (option == "--first-person") {
            settings.firstPerson = true;
        } else if (option == "--load") {
            settings.load = value();
        } else if (option == "--clock") {
            gClockOverride = numberList(value(), 1)[0];
        } else if (option == "--mute") {
            settings.mute = true;
        } else if (option == "--unlocked") {
            settings.unlocked = true;
        } else if (option == "--style") {
            const auto name = value();
            settings.style = name == "hd"      ? garfield::platform::GraphicsStyle::Hd
                             : name == "retro" ? garfield::platform::GraphicsStyle::Retro
                                               : garfield::platform::GraphicsStyle::Original;
        } else if (option == "--walk") {
            settings.walk = true;
        } else if (option == "--tinted") {
            settings.draw.colors = ColorMode::Tinted;
        } else {
            throw std::runtime_error("unbekannte Option: " + std::string(option));
        }
    }

    const auto catalog = garfield::world::levelCatalog();
    for (const float id : levels) {
        const auto found = std::ranges::find_if(
            catalog, [id](const auto& level) { return static_cast<float>(level.id) == id; });
        if (found == catalog.end()) {
            throw std::runtime_error("unbekannte Level-ID (gültig: 2,3,4,5,11,12,13,14)");
        }
        settings.visible[static_cast<std::size_t>(found - catalog.begin())] = true;
    }
    return settings;
}

std::size_t catalogIndex(int level) {
    const auto catalog = garfield::world::levelCatalog();
    const auto found = std::ranges::find_if(catalog, [level](const auto& entry) { return entry.id == level; });
    return static_cast<std::size_t>(found - catalog.begin());
}

// Anzeige des Betrachters: unten links, was die Figur gerade trägt.
void buildInventory(garfield::render::Overlay& overlay, const WalkMode& walk,
                    const garfield::platform::InventoryIcons& icons, std::size_t firstIcon, unsigned width,
                    unsigned height) {
    overlay.clear();
    if (!walk.active()) {
        return;
    }
    // Größe wächst mit dem Fenster.
    const float size = std::max(32.0F, static_cast<float>(height) / 14.0F);
    const float gap = size * 0.1F;
    const auto perRow = std::max<std::size_t>(
        1, static_cast<std::size_t>((static_cast<float>(width) - gap) / (size + gap)));
    std::size_t shown = 0;
    for (const auto& item : walk.carried()) {
        if (const auto icon = icons.index(item)) {
            const float x = gap + static_cast<float>(shown % perRow) * (size + gap);
            const float y = static_cast<float>(height) - static_cast<float>(shown / perRow + 1) * (size + gap);
            overlay.image(firstIcon + *icon, x, y, size, size);
            ++shown;
        }
    }
}

// Im Laufmodus kommen das Level der Figur und seine Nachbarn dazu, und nichts ist abgeschnitten.
void drawScene(D3dRenderer& renderer, const Settings& settings, const WalkMode& walk,
               const garfield::world::Explorer& explorer, const garfield::platform::InventoryIcons& icons,
               std::size_t firstIcon, const garfield::platform::Cast& cast, float time) {
    auto visible = settings.visible;
    auto draw = settings.draw;
    if (walk.active()) {
        for (const int level : walk.levelsInSight()) {
            visible.at(catalogIndex(level)) = true;
        }
        draw.cutHeight = kNoCut;
    }
    garfield::platform::Frame frame;
    frame.visible = visible;
    for (const auto& entry : garfield::world::levelCatalog()) {
        frame.state.push_back({walk.doorPoses(entry.id), walk.gonePickups(entry.id), walk.filledReturns(entry.id),
                               walk.movableOffsets(entry.id), walk.pickupOffsets(entry.id), walk.ballOffsets(entry.id),
                               walk.decorAngles(entry.id, decorClock())});
    }
    if (walk.active()) {
        frame.shadows = garfield::platform::ShadowArea{catalogIndex(explorer.level()), explorer.walker().feet};
    }
    renderer.setFigure(cast.frame(walk.figure(), explorer, time,
                                  [&visible](int level) { return visible.at(catalogIndex(level)); }));
    garfield::render::Overlay overlay;
    buildInventory(overlay, walk, icons, firstIcon, renderer.width(), renderer.height());
    frame.overlay = &overlay;
    renderer.draw(settings.camera, draw, frame);
}

// Liest einen Spielstand; Rückgabe ist die Meldung dazu.
std::string loadSave(Settings& settings, WalkMode& walk, const std::filesystem::path& file) {
    try {
        const auto data = garfield::core::readFile(file);
        const auto state = garfield::world::parseSave({reinterpret_cast<const char*>(data.data()), data.size()});
        if (!walk.restore(settings.camera, state)) {
            return "Spielstand passt nicht zu diesen Daten";
        }
        settings.draw.markers = false;
        return "Spielstand geladen";
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Laden: %s\n", error.what());
        return "Kein lesbarer Spielstand";
    }
}

void startWalking(Settings& settings, WalkMode& walk) {
    const auto catalog = garfield::world::levelCatalog();
    std::vector<int> levels;
    for (std::size_t i = 0; i < kLevelCount; ++i) {
        if (settings.visible[i]) {
            levels.push_back(catalog[i].id);
        }
    }
    if (walk.enter(settings.camera, levels)) {
        settings.draw.markers = false;
    }
}

std::wstring widen(std::string_view text) {
    const int length = static_cast<int>(text.size());
    std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), length, nullptr, 0)),
                      L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), length, wide.data(), static_cast<int>(wide.size()));
    return wide;
}

// Meldung in Titelzeile und Konsole.
void announce(App& app, std::string message) {
    std::puts(message.c_str());
    app.message = std::move(message);
}

// E: an der Stange loslassen, sonst die Tür davor benutzen, sonst an eine Stange greifen.
void interact(App& app) {
    app.message.clear();
    if (app.walk->climbing()) {
        app.walk->toggleClimb();
        return;
    }
    const auto action = app.walk->useDoor(app.settings.camera);
    if (action.door.empty()) {
        if (app.walk->toggleClimb()) {
            announce(app, "An der Stange: W/S klettern, A/D drumherum, Leertaste abspringen, E loslassen");
        } else if (!app.walk->useDrawer(app.settings.camera) && app.walk->useGenerator()) {
            announce(app, "Da kommt etwas heraus");
        }
    }
    if (!action.locked) {
        return;
    }
    for (const auto& lock : garfield::world::locks()) {
        if (lock.door == action.door) {
            announce(app, "Verschlossen: " + std::string(lock.room));
        }
    }
}

std::string progress(const WalkMode& walk, PickupKind kind) {
    return std::to_string(walk.takenCount(kind)) + "/" + std::to_string(walk.pickupCount(kind));
}

void announcePickups(App& app, const std::vector<garfield::world::Pickup>& found) {
    for (const auto& item : found) {
        // Welcher Jingle im Spiel wozu gehört, ist nicht bekannt; diese Wahl ist unsere.
        app.audio->jingle(item.kind == PickupKind::Key           ? "JINGLE1.VAG"
                          : item.kind == PickupKind::JigsawPiece ? "JINGLE3.VAG"
                                                                 : "JINGLE2.VAG");
        if (item.kind == PickupKind::Item) {
            announce(app, "Mitgenommen: " + item.name);
            continue;
        }
        if (item.kind == PickupKind::JigsawPiece) {
            announce(app, "Puzzleteil gefunden (" + progress(*app.walk, item.kind) + ")");
            continue;
        }
        for (const auto& lock : garfield::world::locks()) {
            if (lock.key == item.name) {
                announce(app, "Schlüssel gefunden: " + std::string(lock.room));
            }
        }
    }
}

std::string errandProgress(const WalkMode& walk) {
    return std::to_string(walk.errands().done()) + "/" + std::to_string(walk.errands().total());
}

// Der Spielstand liegt im Arbeitsordner, aus dem der Betrachter gestartet wird.
constexpr const char* kSaveFile = "garfield.sav";

void saveGame(App& app) {
    app.message.clear();
    if (!app.walk->active()) {
        return;
    }
    std::ofstream out(kSaveFile, std::ios::binary | std::ios::trunc);
    out << garfield::world::writeSave(app.walk->save());
    announce(app, out.flush() ? "Gespeichert" : "Speichern fehlgeschlagen");
}

void loadGame(App& app) {
    app.message.clear();
    announce(app, loadSave(app.settings, *app.walk, kSaveFile));
}

void updateTitle(HWND window, const App& app) {
    std::wstring title = L"Garfield Viewer  |  Level:";
    const auto catalog = garfield::world::levelCatalog();
    for (std::size_t i = 0; i < kLevelCount; ++i) {
        if (app.settings.visible[i]) {
            title += L" " + std::to_wstring(i + 1) + L"=";
            title.append(catalog[i].name.begin(), catalog[i].name.end());
        }
    }
    if (app.walk->active()) {
        const auto name = catalog[catalogIndex(app.walk->level())].name;
        title += L"  |  Laufen in ";
        title.append(name.begin(), name.end());
        title += L"  |  Schlüssel " + widen(progress(*app.walk, PickupKind::Key));
        title += L"  |  Puzzleteile " + widen(progress(*app.walk, PickupKind::JigsawPiece));
        title += L"  |  Aufgeräumt " + widen(errandProgress(*app.walk));
        title += L"  |  Dabei " + std::to_wstring(app.walk->carriedCount());
        if (!app.message.empty()) {
            title += L"  |  " + widen(app.message);
        }
    } else if (app.settings.draw.cutHeight < kNoCut) {
        title += L"  |  Schnitt bei Y=" + std::to_wstring(static_cast<int>(app.settings.draw.cutHeight));
    }
    SetWindowTextW(window, title.c_str());
}

void onKey(HWND window, App& app, WPARAM key) {
    auto& draw = app.settings.draw;
    if (key >= '1' && key < '1' + kLevelCount) {
        app.settings.visible[key - '1'] = !app.settings.visible[key - '1'];
    } else if (key == 'C') {
        draw.collision = !draw.collision;
    } else if (key == 'K') {
        draw.cameraMesh = !draw.cameraMesh;
    } else if (key == 'M') {
        draw.models = !draw.models;
    } else if (key == 'O') {
        draw.markers = !draw.markers;
    } else if (key == 'V') {
        draw.colors = draw.colors == ColorMode::Textured ? ColorMode::Baked
                      : draw.colors == ColorMode::Baked  ? ColorMode::Tinted
                                                         : ColorMode::Textured;
    } else if (key == 'E' && app.walk->active()) {
        interact(app);
    } else if (key == 'L') {
        app.walk->unlockAll();
        announce(app, "Alle Türen aufgeschlossen");
    } else if (key == VK_F5) {
        saveGame(app);
    } else if (key == VK_F9) {
        loadGame(app);
    } else if (key == 'U') {
        app.audio->toggleMute();
    } else if (key == 'T') {
        app.walk->toggleView(app.settings.camera);
    } else if (key == 'F') {
        draw.doors = !draw.doors;
    } else if (key == 'G') {
        if (app.walk->active()) {
            app.walk->leave();
            draw.markers = true;
        } else {
            startWalking(app.settings, *app.walk);
        }
    } else if (key == 'B') {
        draw.cullBackfaces = !draw.cullBackfaces;
    } else if (key == 'N') {
        draw.hideScenery = !draw.hideScenery;
    } else if (key == VK_NEXT || key == VK_PRIOR) {
        if (draw.cutHeight >= kNoCut) {
            draw.cutHeight = app.settings.camera.position.y;
        }
        draw.cutHeight += key == VK_PRIOR ? kCutStep : -kCutStep;
    } else if (key == VK_HOME) {
        draw.cutHeight = kNoCut;
    } else if (key == VK_ESCAPE) {
        DestroyWindow(window);
        return;
    }
    updateTitle(window, app);
}

LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!app) {
        return DefWindowProcW(window, message, wParam, lParam);
    }
    switch (message) {
    case WM_SIZE:
        app->renderer->resize(LOWORD(lParam), HIWORD(lParam));
        return 0;
    case WM_KEYDOWN:
        // Gehaltene Tasten sollen Türen und Anzeigen nicht ständig umschalten.
        if ((lParam & (1 << 30)) == 0 || wParam == VK_NEXT || wParam == VK_PRIOR) {
            onKey(window, *app, wParam);
        }
        return 0;
    case WM_RBUTTONDOWN:
        app->looking = true;
        app->lastMouse = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        SetCapture(window);
        return 0;
    case WM_RBUTTONUP:
        app->looking = false;
        ReleaseCapture();
        return 0;
    case WM_MOUSEMOVE:
        if (app->looking) {
            const POINT now{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            // Maus nach rechts dreht nach rechts; im rechtshändigen System sinkt dabei der Yaw.
            app->settings.camera.rotate(-0.25F * static_cast<float>(now.x - app->lastMouse.x),
                                        -0.25F * static_cast<float>(now.y - app->lastMouse.y));
            app->lastMouse = now;
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

bool keyDown(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

float keyAxis(int positive, int negative) {
    return (keyDown(positive) ? 1.0F : 0.0F) - (keyDown(negative) ? 1.0F : 0.0F);
}

void moveCamera(FlyCamera& camera, float seconds) {
    const float step = kSpeed * seconds * (keyDown(VK_SHIFT) ? 3.0F : 1.0F);
    camera.move(step * keyAxis('W', 'S'), step * keyAxis('D', 'A'), step * keyAxis('E', 'Q'));
}

// Ohne Fokus läuft nur die Schwerkraft weiter.
void advance(HWND window, App& app, float seconds) {
    const bool focused = GetForegroundWindow() == window;
    if (!app.walk->active()) {
        if (focused) {
            moveCamera(app.settings.camera, seconds);
        }
        return;
    }
    WalkInput input;
    if (focused) {
        input = {keyAxis('W', 'S'), keyAxis('D', 'A'), keyDown(VK_SHIFT), keyDown(VK_SPACE)};
    }
    const int level = app.walk->level();
    const std::size_t tidied = app.walk->errands().done();
    app.walk->update(app.settings.camera, input, seconds);
    app.audio->music(garfield::platform::musicOf(app.walk->level()));
    const auto found = app.walk->newPickups();
    announcePickups(app, found);
    const bool delivered = app.walk->errands().done() != tidied;
    if (delivered) {
        app.audio->jingle("JINGLE4.VAG");
        announce(app, "Zurückgestellt (" + errandProgress(*app.walk) + ")");
    }
    if (app.walk->level() != level || !found.empty() || delivered) {
        updateTitle(window, app);
    }
}

// Garfield liegt in jedem Level-Archiv gleich; genommen wird der aus dem Erdgeschoss.
std::unique_ptr<garfield::world::Character> loadCharacter(const Settings& settings) {
    const auto archive = garfield::formats::PakArchive::open(settings.data / "GROUND.PAK");
    return garfield::world::Character::load(archive);
}

struct Scene {
    std::unique_ptr<garfield::world::Explorer> explorer;
    std::unique_ptr<WalkMode> walk;
    std::unique_ptr<garfield::platform::Cast> cast;
};

// Lädt alle Level auf die Grafikkarte; der Laufmodus behält davon nur Kollision und Übergänge.
Scene loadLevels(const Settings& settings, D3dRenderer& renderer, const garfield::world::Character& character) {
    garfield::world::World world;
    const auto catalog = garfield::world::levelCatalog();
    std::vector<garfield::world::DoorCopy> doors;
    for (std::size_t i = 0; i < kLevelCount; ++i) {
        const auto found = garfield::world::findDoors(world.load(catalog[i], settings.data));
        doors.insert(doors.end(), found.begin(), found.end());
    }
    // Erst jetzt aufbauen: Die Kulisse eines Levels hängt von den Türen der anderen ab.
    for (std::size_t i = 0; i < kLevelCount; ++i) {
        const auto& level = world.load(catalog[i], settings.data);
        renderer.addLevel(garfield::render::buildLevelGeometry(level, doors), kTints[i]);
    }
    auto explorer = std::make_unique<garfield::world::Explorer>(world);
    auto walk = std::make_unique<WalkMode>(*explorer, character);
    if (settings.firstPerson) {
        FlyCamera unused;
        walk->toggleView(unused);  // noch nicht aktiv, es wird keine Kamera bewegt
    }
    if (settings.unlocked) {
        walk->unlockAll();
    }
    auto cast = std::make_unique<garfield::platform::Cast>(character, world, settings.data);
    renderer.setFigureTextures(cast->textures());
    return {std::move(explorer), std::move(walk), std::move(cast)};
}

std::size_t addIcons(D3dRenderer& renderer, const garfield::platform::InventoryIcons& icons) {
    std::size_t first = 0;
    bool any = false;
    for (const auto* texture : icons.textures()) {
        const std::size_t index = renderer.addOverlayTexture(*texture);
        first = any ? first : index;
        any = true;
    }
    return first;
}

int runWindow(Settings settings) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = windowProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // Pfeil
    windowClass.lpszClassName = L"GarfieldViewer";
    RegisterClassW(&windowClass);

    RECT frame{0, 0, 1600, 900};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    const HWND window = CreateWindowW(windowClass.lpszClassName, L"Garfield Viewer", WS_OVERLAPPEDWINDOW,
                                      CW_USEDEFAULT, CW_USEDEFAULT, frame.right - frame.left,
                                      frame.bottom - frame.top, nullptr, nullptr, instance, nullptr);
    if (!window) {
        throw std::runtime_error("Fenster konnte nicht erzeugt werden");
    }
    RECT client{};
    GetClientRect(window, &client);
    D3dRenderer renderer(window, static_cast<unsigned>(client.right), static_cast<unsigned>(client.bottom));
    renderer.setStyle(settings.style);
    const auto character = loadCharacter(settings);
    const auto [explorer, walk, cast] = loadLevels(settings, renderer, *character);
    const garfield::platform::InventoryIcons icons(settings.data);
    const std::size_t firstIcon = addIcons(renderer, icons);
    if (settings.walk) {
        startWalking(settings, *walk);
    }
    if (settings.load) {
        loadSave(settings, *walk, *settings.load);
    }

    Audio audio(settings.data / "AUDIO");
    if (settings.mute) {
        audio.toggleMute();
    }
    App app{std::move(settings), &renderer, walk.get(), &audio};
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));
    ShowWindow(window, SW_SHOWNORMAL);
    updateTitle(window, app);

    std::puts(
        "Steuerung: rechte Maustaste = umsehen, WASD = bewegen, Q/E = runter/hoch, Shift = schnell\n"
        "  1-8 Level ein/aus (1 Keller, 2 Erdgeschoss, 3 1. Stock, 4 Dachboden, 5 Garten,\n"
        "      6 Garage, 7 Spielzimmer, 8 Den)\n"
        "  G Laufen/Fliegen (beim Laufen: WASD, Shift rennen, Leertaste springen, E Tür/Stange/Schublade, T Ansicht, U Ton aus/an, L alles aufschließen), F Türmodelle\n"
        "  F5 speichern, F9 laden (garfield.sav im Arbeitsordner)\n"
        "  Bild auf/ab = Schnitthöhe, Pos1 = kein Schnitt\n"
        "  C Kollision, K Kameramesh, M Modelle, O Marker, V Texturen/Licht/Levelfarben, B Rückseiten, N Kulisse\n"
        "  Esc beendet");

    auto previous = std::chrono::steady_clock::now();
    float time = 0.0F;  // Laufzeit für die Bewegungen der Statisten
    MSG message{};
    while (message.message != WM_QUIT) {
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
            continue;
        }
        const auto now = std::chrono::steady_clock::now();
        const float seconds = std::min(std::chrono::duration<float>(now - previous).count(), 0.1F);
        previous = now;
        if (IsIconic(window)) {
            Sleep(50);
            continue;
        }
        advance(window, app, seconds);
        time += seconds;
        drawScene(renderer, app.settings, *walk, *explorer, icons, firstIcon, *cast, time);
        renderer.present();
    }
    return 0;
}

int runScreenshot(Settings settings) {
    D3dRenderer renderer(nullptr, 1600, 900);
    renderer.setStyle(settings.style);
    const auto character = loadCharacter(settings);
    const auto [explorer, walk, cast] = loadLevels(settings, renderer, *character);
    const garfield::platform::InventoryIcons icons(settings.data);
    const std::size_t firstIcon = addIcons(renderer, icons);
    if (settings.walk) {
        startWalking(settings, *walk);
    }
    if (settings.load) {
        loadSave(settings, *walk, *settings.load);
    }
    drawScene(renderer, settings, *walk, *explorer, icons, firstIcon, *cast, 0.0F);
    renderer.saveBitmap(*settings.screenshot);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    try {
        auto settings = parseArguments(argc, argv);
        return settings.screenshot ? runScreenshot(std::move(settings)) : runWindow(std::move(settings));
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Fehler: %s\n", error.what());
        return 1;
    }
}

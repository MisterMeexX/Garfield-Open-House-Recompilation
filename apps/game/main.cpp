// Garfield (PS2) als PC-Programm. Liest die Spieldaten aus extracted/DATA; fehlen sie, fragt ein
// Dialog nach dem eigenen Disc-Abbild.
//
// Optionen:
//   --data <Ordner>        Standard: extracted/DATA
//   --home <Ordner>        Einstellungen, Spielstand, Bestzeiten (Standard: Arbeitsordner)
//   --iso <Datei>          dieses Abbild entpacken, statt zu fragen
//   --language en|de|fr|es|it|nl
//   --mute                 ohne Ton
//   --windowed             nicht im Vollbild starten (Standard; F11 schaltet um)
//   --fullscreen           im Vollbild starten
//   --screenshot <a.bmp>   ein Bild ohne Fenster rendern und beenden
//   --screen <name>        dazu: title, languages, play, pause, options, tasks, jigsaw, results, speedrun
//   --selftest <log.txt>   Menüs und Spielablauf mit nachgestellten Eingaben prüfen

#include <windows.h>
#include <windowsx.h>

#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "game_app.h"
#include "launcher.h"
#include "selftest.h"

namespace {

using garfield::app::AppOptions;
using garfield::app::GameApp;
using garfield::platform::D3dRenderer;

struct Arguments {
    AppOptions app;
    std::optional<std::filesystem::path> iso;
    std::optional<std::filesystem::path> screenshot;
    std::optional<std::filesystem::path> selftest;
    std::string screen = "title";
    bool fullscreen = false;
};

struct Window {
    D3dRenderer* renderer = nullptr;
    GameApp* app = nullptr;
    const AppOptions* options = nullptr;
    bool looking = false;
    POINT lastMouse{};
    bool fullscreen = false;
    WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT), 0, 0, {}, {}, {}};
};

// Nur für Kürzel und Meldungen: alles außerhalb von ASCII wird zu '?'.
std::string narrow(const std::wstring& text) {
    std::string result;
    for (const wchar_t c : text) {
        result.push_back(c < 128 ? static_cast<char>(c) : '?');
    }
    return result;
}

Arguments parseArguments() {
    Arguments result;
    int count = 0;
    wchar_t** raw = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!raw) {
        return result;
    }
    const std::vector<std::wstring> arguments(raw, raw + count);
    LocalFree(raw);
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        const auto& option = arguments[i];
        const auto value = [&]() -> const std::wstring& {
            if (i + 1 >= arguments.size()) {
                throw std::runtime_error("missing value for " + narrow(option));
            }
            return arguments[++i];
        };
        if (option == L"--data") {
            result.app.data = value();
        } else if (option == L"--home") {
            result.app.home = value();
        } else if (option == L"--iso") {
            result.iso = value();
        } else if (option == L"--language") {
            result.app.language = garfield::game::languageFromCode(narrow(value()));
        } else if (option == L"--mute") {
            result.app.mute = true;
        } else if (option == L"--fullscreen") {
            result.fullscreen = true;
        } else if (option == L"--windowed") {
            result.fullscreen = false;
        } else if (option == L"--screenshot") {
            result.screenshot = value();
        } else if (option == L"--selftest") {
            result.selftest = value();
        } else if (option == L"--screen") {
            result.screen = narrow(value());
        } else {
            throw std::runtime_error("unknown option: " + narrow(option));
        }
    }
    return result;
}

// Randloses Vollbild auf dem Bildschirm des Fensters und zurück.
void toggleFullscreen(HWND window, Window& state) {
    state.fullscreen = !state.fullscreen;
    if (state.fullscreen) {
        MONITORINFO monitor{sizeof(MONITORINFO), {}, {}, 0};
        GetWindowPlacement(window, &state.placement);
        GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY), &monitor);
        SetWindowLongPtrW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        const RECT& area = monitor.rcMonitor;
        SetWindowPos(window, HWND_TOP, area.left, area.top, area.right - area.left, area.bottom - area.top,
                     SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrW(window, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(window, &state.placement);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
}

LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!state) {
        return DefWindowProcW(window, message, wParam, lParam);
    }
    switch (message) {
    case WM_SIZE:
        if (state->renderer) {
            state->renderer->resize(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_F11 && (lParam & (1 << 30)) == 0) {
            toggleFullscreen(window, *state);
        } else if (wParam == VK_F1 && (lParam & (1 << 30)) == 0 && state->app && state->options) {
            if (state->looking) {
                state->looking = false;
                ReleaseCapture();
            }
            auto settings = state->app->settings();
            const auto target = state->options->data.parent_path().empty()
                                    ? std::filesystem::path("extracted")
                                    : state->options->data.parent_path();
            if (garfield::app::showLauncher(window, state->options->data, target, settings, false, true)) {
                state->app->applyLauncherSettings(settings);
            }
        }
        return 0;
    case WM_SYSKEYDOWN:
        if (wParam == VK_RETURN) {
            toggleFullscreen(window, *state);
            return 0;
        }
        break;
    case WM_RBUTTONDOWN:
        state->looking = true;
        state->lastMouse = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        SetCapture(window);
        return 0;
    case WM_RBUTTONUP:
        state->looking = false;
        ReleaseCapture();
        return 0;
    case WM_MOUSEMOVE:
        if (state->looking && state->app) {
            const POINT now{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            state->app->mouseLook(now.x - state->lastMouse.x, now.y - state->lastMouse.y);
            state->lastMouse = now;
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// false, wenn der Spieler abgebrochen hat.
bool prepareData(Arguments& arguments) {
    namespace app = garfield::app;
    if (app::hasGameData(arguments.app.data)) {
        return true;
    }
    auto image = arguments.iso;
    if (!image) {
        image = app::askForImage();
    }
    if (!image) {
        return false;
    }
    // Das Abbild enthält den Ordner DATA; er landet in dem Ordner über `data`.
    const auto target = arguments.app.data.parent_path().empty() ? std::filesystem::path("extracted")
                                                                 : arguments.app.data.parent_path();
    if (!app::extractImage(*image, target, !arguments.screenshot)) {
        return false;
    }
    if (!app::hasGameData(arguments.app.data)) {
        throw std::runtime_error("The disc image does not contain all game archives.");
    }
    return true;
}

int run(Arguments arguments, int show) {
    const bool interactive = !arguments.selftest && !arguments.screenshot && !arguments.iso;
    if (interactive) {
        const auto target = arguments.app.data.parent_path().empty()
                                ? std::filesystem::path("extracted")
                                : arguments.app.data.parent_path();
        auto settings = garfield::app::loadLauncherSettings(arguments.app.home);
        const bool dataReady = garfield::app::hasGameData(arguments.app.data);
        if (!dataReady || !settings.skipLauncher) {
            if (!garfield::app::showLauncher(nullptr, arguments.app.data, target, settings, !dataReady, false)) {
                return 0;
            }
            garfield::app::saveLauncherSettings(arguments.app.home, settings);
        }
    }
    if (!prepareData(arguments)) {
        return 0;
    }
    if (arguments.selftest) {
        D3dRenderer renderer(nullptr, 640, 360);
        return garfield::app::runSelftest(renderer, arguments.app, *arguments.selftest) ? 0 : 1;
    }
    if (arguments.screenshot) {
        D3dRenderer renderer(nullptr, 1600, 900);
        // Nur `--screen video...` spielt die Videos der Disc; alle anderen Bilder entstehen ohne.
        arguments.app.videos = arguments.screen.rfind("video", 0) == 0;
        GameApp app(nullptr, renderer, arguments.app);
        app.preview(arguments.screen);
        renderer.saveBitmap(*arguments.screenshot);
        return 0;
    }

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = windowProcedure;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // Pfeil
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    windowClass.lpszClassName = L"GarfieldGame";
    RegisterClassW(&windowClass);

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const LONG width = std::min<LONG>(1600, (work.right - work.left) * 9 / 10);
    RECT frame{0, 0, width, width * 9 / 16};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    const HWND window = CreateWindowW(windowClass.lpszClassName, L"Garfield – Version 0.5 Alpha (0.5.0-alpha)",
                                      WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                      CW_USEDEFAULT, frame.right - frame.left, frame.bottom - frame.top, nullptr,
                                      nullptr, instance, nullptr);
    if (!window) {
        throw std::runtime_error("The window could not be created.");
    }
    ShowWindow(window, show);
    SetForegroundWindow(window);

    Window state;
    state.options = &arguments.app;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
    if (arguments.fullscreen) {
        toggleFullscreen(window, state);
    }
    RECT client{};
    GetClientRect(window, &client);
    D3dRenderer renderer(window, static_cast<unsigned>(client.right), static_cast<unsigned>(client.bottom));
    state.renderer = &renderer;
    GameApp app(window, renderer, arguments.app);
    state.app = &app;

    // Erst ab hier läuft die Uhr: Das Laden zählt nicht.
    auto previous = std::chrono::steady_clock::now();
    MSG message{};
    while (message.message != WM_QUIT) {
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
            continue;
        }
        const auto now = std::chrono::steady_clock::now();
        const float seconds = std::chrono::duration<float>(now - previous).count();
        previous = now;
        const bool minimized = IsIconic(window) != FALSE;
        if (!app.frame(!minimized && GetForegroundWindow() == window, seconds)) {
            DestroyWindow(window);
            continue;
        }
        if (minimized) {
            Sleep(50);
        } else {
            renderer.present();
        }
    }
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    bool quiet = false;
    try {
        auto arguments = parseArguments();
        quiet = arguments.screenshot.has_value() || arguments.selftest.has_value();
        return run(std::move(arguments), show);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Error: %s\n", error.what());
        if (!quiet) {
            MessageBoxA(nullptr, error.what(), "Garfield", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}

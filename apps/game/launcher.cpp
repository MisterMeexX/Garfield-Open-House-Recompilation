#include "launcher.h"

#include <windows.h>

#include <commctrl.h>
#include <commdlg.h>
#include <objbase.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <array>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "formats/iso9660.h"

namespace garfield::app {
namespace {

constexpr std::array<const char*, 11> kArchives{"STARTUP.PAK", "FRONTEND.PAK", "JIGSAW.PAK", "BASEMENT.PAK",
                                                "GROUND.PAK",  "FIRST.PAK",    "ATTIC.PAK",  "GARDEN.PAK",
                                                "GARAGE.PAK",  "GAMES.PAK",    "DEN.PAK"};

constexpr const char* kSettingsFile = "garfield.cfg";

// Gehört die Datei zu dem, was das Spiel (und die Analysewerkzeuge) brauchen?
bool wanted(const std::string& path) {
    return path.starts_with("DATA/") || path == "SYSTEM.CNF" || path.starts_with("SLES_") || path.starts_with("SLUS_");
}

// Fortschrittsfenster der Windows-Shell.
class Progress {
public:
    explicit Progress(bool show) {
        if (show && SUCCEEDED(CoCreateInstance(CLSID_ProgressDialog, nullptr, CLSCTX_INPROC_SERVER,
                                               IID_PPV_ARGS(&dialog_)))) {
            dialog_->SetTitle(L"Garfield");
            dialog_->SetLine(1, L"Extracting the game data from your disc image...", FALSE, nullptr);
            dialog_->StartProgressDialog(nullptr, nullptr, PROGDLG_NORMAL | PROGDLG_AUTOTIME, nullptr);
        }
    }
    ~Progress() {
        if (dialog_) {
            dialog_->StopProgressDialog();
        }
    }
    Progress(const Progress&) = delete;
    Progress& operator=(const Progress&) = delete;

    bool update(std::uint64_t done, std::uint64_t total) {
        if (!dialog_) {
            return true;
        }
        dialog_->SetProgress64(done, total);
        return !dialog_->HasUserCancelled();
    }

private:
    Microsoft::WRL::ComPtr<IProgressDialog> dialog_;
};

struct Com {
    bool initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    ~Com() {
        if (initialized) {
            CoUninitialize();
        }
    }
};

enum ControlId : int {
    kIdTabs = 100,
    kIdSetupStatus = 101,
    kIdSetupInfo = 102,
    kIdExtractButton = 103,
    kIdPresetLabel = 201,
    kIdPresetOriginal = 202,
    kIdPresetComfort = 203,
    kIdGraphicsLabel = 204,
    kIdGraphicsCombo = 205,
    kIdTimerLabel = 206,
    kIdTimerCombo = 207,
    kIdOdieLabel = 208,
    kIdOdieCombo = 209,
    kIdSpeedrunCheck = 210,
    kIdSkipCheck = 211,
    kIdStartButton = IDOK,
    kIdCancelButton = IDCANCEL,
};

struct LauncherState {
    const std::filesystem::path* data = nullptr;
    const std::filesystem::path* target = nullptr;
    game::Settings working;
    bool inGame = false;
    bool accepted = false;
    bool closed = false;
    HFONT font = nullptr;

    HWND tabs = nullptr;
    HWND setupStatus = nullptr;
    HWND setupInfo = nullptr;
    HWND extractButton = nullptr;

    HWND presetLabel = nullptr;
    HWND presetOriginal = nullptr;
    HWND presetComfort = nullptr;
    HWND graphicsLabel = nullptr;
    HWND graphicsCombo = nullptr;
    HWND timerLabel = nullptr;
    HWND timerCombo = nullptr;
    HWND odieLabel = nullptr;
    HWND odieCombo = nullptr;
    HWND speedrunCheck = nullptr;
    HWND skipCheck = nullptr;

    HWND startButton = nullptr;
    HWND cancelButton = nullptr;
};

void syncTabVisibility(LauncherState& state) {
    const int tab = TabCtrl_GetCurSel(state.tabs);
    const int showSetup = tab == 0 ? SW_SHOW : SW_HIDE;
    const int showOptions = tab == 1 ? SW_SHOW : SW_HIDE;

    ShowWindow(state.setupStatus, showSetup);
    ShowWindow(state.setupInfo, showSetup);
    ShowWindow(state.extractButton, showSetup);

    ShowWindow(state.presetLabel, showOptions);
    ShowWindow(state.presetOriginal, showOptions);
    ShowWindow(state.presetComfort, showOptions);
    ShowWindow(state.graphicsLabel, showOptions);
    ShowWindow(state.graphicsCombo, showOptions);
    ShowWindow(state.timerLabel, showOptions);
    ShowWindow(state.timerCombo, showOptions);
    ShowWindow(state.odieLabel, showOptions);
    ShowWindow(state.odieCombo, showOptions);
    ShowWindow(state.speedrunCheck, showOptions);
    ShowWindow(state.skipCheck, showOptions);
}

void syncDataStatus(LauncherState& state) {
    const bool ready = hasGameData(*state.data);
    SetWindowTextW(state.setupStatus,
                   ready ? L"Status: Spieldaten gefunden und bereit (extracted/DATA)."
                         : L"Status: Spieldaten fehlen – bitte PS2-Abbild (.iso / .bin+.cue) wählen.");
    EnableWindow(state.startButton, ready ? TRUE : FALSE);
}

void syncControlsFromSettings(LauncherState& state) {
    const int gfx = state.working.graphics == game::Graphics::Original ? 0
                  : state.working.graphics == game::Graphics::Hd       ? 1
                                                                       : 2;
    SendMessageW(state.graphicsCombo, CB_SETCURSEL, static_cast<WPARAM>(gfx), 0);

    const int tmr = state.working.timer == game::HouseTimer::Original ? 0
                  : state.working.timer == game::HouseTimer::Standard ? 1
                  : state.working.timer == game::HouseTimer::Long     ? 2
                                                                      : 3;
    SendMessageW(state.timerCombo, CB_SETCURSEL, static_cast<WPARAM>(tmr), 0);

    SendMessageW(state.odieCombo, CB_SETCURSEL, static_cast<WPARAM>(state.working.odieTamed ? 1 : 0), 0);
    SendMessageW(state.speedrunCheck, BM_SETCHECK, state.working.speedrun ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(state.skipCheck, BM_SETCHECK, state.working.skipLauncher ? BST_CHECKED : BST_UNCHECKED, 0);
}

void readSettingsFromControls(LauncherState& state) {
    const int gfx = static_cast<int>(SendMessageW(state.graphicsCombo, CB_GETCURSEL, 0, 0));
    state.working.graphics = gfx == 0 ? game::Graphics::Original
                           : gfx == 1 ? game::Graphics::Hd
                                      : game::Graphics::Retro;

    const int tmr = static_cast<int>(SendMessageW(state.timerCombo, CB_GETCURSEL, 0, 0));
    state.working.timer = tmr == 0 ? game::HouseTimer::Original
                        : tmr == 1 ? game::HouseTimer::Standard
                        : tmr == 2 ? game::HouseTimer::Long
                                   : game::HouseTimer::Off;

    const int odie = static_cast<int>(SendMessageW(state.odieCombo, CB_GETCURSEL, 0, 0));
    state.working.odieTamed = odie == 1;

    state.working.speedrun = SendMessageW(state.speedrunCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
    state.working.skipLauncher = SendMessageW(state.skipCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
}

LRESULT CALLBACK launcherProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<LauncherState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message) {
    case WM_NOTIFY:
        if (state && reinterpret_cast<NMHDR*>(lParam)->idFrom == kIdTabs &&
            reinterpret_cast<NMHDR*>(lParam)->code == TCN_SELCHANGE) {
            syncTabVisibility(*state);
            return 0;
        }
        break;
    case WM_COMMAND:
        if (!state) {
            break;
        }
        switch (LOWORD(wParam)) {
        case kIdExtractButton:
            if (HIWORD(wParam) == BN_CLICKED) {
                try {
                    if (const auto image = askForImage()) {
                        extractImage(*image, *state->target, true);
                        syncDataStatus(*state);
                    }
                } catch (const std::exception& error) {
                    MessageBoxA(window, error.what(), "Garfield – Setup", MB_OK | MB_ICONERROR);
                }
                return 0;
            }
            break;
        case kIdPresetOriginal:
            if (HIWORD(wParam) == BN_CLICKED) {
                readSettingsFromControls(*state);
                game::applyPresetOriginal(state->working);
                syncControlsFromSettings(*state);
                return 0;
            }
            break;
        case kIdPresetComfort:
            if (HIWORD(wParam) == BN_CLICKED) {
                readSettingsFromControls(*state);
                game::applyPresetComfort(state->working);
                syncControlsFromSettings(*state);
                return 0;
            }
            break;
        case kIdStartButton:
            if (HIWORD(wParam) == BN_CLICKED) {
                readSettingsFromControls(*state);
                state->accepted = true;
                state->closed = true;
                return 0;
            }
            break;
        case kIdCancelButton:
            if (HIWORD(wParam) == BN_CLICKED) {
                state->accepted = false;
                state->closed = true;
                return 0;
            }
            break;
        default:
            break;
        }
        break;
    case WM_CLOSE:
        if (state) {
            state->accepted = false;
            state->closed = true;
        }
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

}  // namespace

bool hasGameData(const std::filesystem::path& data) {
    std::error_code ignored;
    for (const char* archive : kArchives) {
        if (!std::filesystem::is_regular_file(data / archive, ignored)) {
            return false;
        }
    }
    return std::filesystem::is_directory(data / "AUDIO" / "MUSIC", ignored);
}

std::optional<std::filesystem::path> askForImage() {
    std::vector<wchar_t> file(32768, L'\0');
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.lpstrTitle = L"Please select your original Garfield PS2 ISO file";
    dialog.lpstrFilter = L"PS2 disc image (*.iso;*.bin;*.cue)\0*.iso;*.bin;*.cue\0All files\0*.*\0";
    dialog.lpstrFile = file.data();
    dialog.nMaxFile = static_cast<DWORD>(file.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    if (!GetOpenFileNameW(&dialog)) {
        return std::nullopt;
    }
    return std::filesystem::path(file.data());
}

bool extractImage(const std::filesystem::path& image, const std::filesystem::path& target, bool showProgress) {
    const auto disc = formats::IsoImage::open(image);
    std::uint64_t total = 0;
    bool garfield = false;
    for (const auto& file : disc.files()) {
        total += wanted(file.path) ? file.size : 0;
        garfield = garfield || file.path == "DATA/GROUND.PAK";
    }
    if (!garfield) {
        throw std::runtime_error("This disc image does not contain the Garfield game data.");
    }

    // Erst daneben entpacken, damit ein Abbruch keinen halben Ordner zurücklässt.
    std::error_code ignored;
    const bool fresh = !std::filesystem::exists(target, ignored);
    const std::filesystem::path folder = fresh ? std::filesystem::path(target.wstring() + L".partial") : target;

    const Com com;
    Progress progress(showProgress);
    std::uint64_t done = 0;
    for (const auto& file : disc.files()) {
        if (!wanted(file.path)) {
            continue;
        }
        if (!progress.update(done, total)) {
            return false;
        }
        disc.extract(file, folder / std::filesystem::path(file.path));
        done += file.size;
    }
    if (fresh) {
        std::filesystem::rename(folder, target);
    }
    return true;
}

game::Settings loadLauncherSettings(const std::filesystem::path& home) {
    std::ifstream in(home / kSettingsFile, std::ios::binary);
    if (!in) {
        return {};
    }
    const std::string text(std::istreambuf_iterator<char>(in), {});
    return game::parseSettings(text);
}

bool saveLauncherSettings(const std::filesystem::path& home, const game::Settings& settings) {
    const std::filesystem::path file = home / kSettingsFile;
    std::filesystem::path partial = file;
    partial += ".tmp";
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out << game::writeSettings(settings);
        if (!out.flush()) {
            return false;
        }
    }
    std::error_code error;
    std::filesystem::rename(partial, file, error);
    return !error;
}

bool showLauncher(HWND parent, const std::filesystem::path& data, const std::filesystem::path& target,
                  game::Settings& settings, bool startOnSetupTab, bool inGame) {
    INITCOMMONCONTROLSEX icc{sizeof(INITCOMMONCONTROLSEX), ICC_TAB_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.lpfnWndProc = launcherProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"GarfieldLauncher";
    RegisterClassW(&wc);

    const UINT dpi = parent ? GetDpiForWindow(parent) : GetDpiForSystem();
    const auto s = [dpi](int v) { return MulDiv(v, static_cast<int>(dpi), 96); };

    const int winW = s(520);
    const int winH = s(400);
    RECT frame{0, 0, winW, winH};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&frame, style, FALSE);

    int posX = CW_USEDEFAULT;
    int posY = CW_USEDEFAULT;
    if (parent) {
        RECT pr{};
        GetWindowRect(parent, &pr);
        posX = pr.left + ((pr.right - pr.left) - (frame.right - frame.left)) / 2;
        posY = pr.top + ((pr.bottom - pr.top) - (frame.bottom - frame.top)) / 2;
    } else {
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        posX = work.left + ((work.right - work.left) - (frame.right - frame.left)) / 2;
        posY = work.top + ((work.bottom - work.top) - (frame.bottom - frame.top)) / 2;
    }

    const HWND window = CreateWindowW(wc.lpszClassName, L"Garfield – Version 0.5 Alpha (0.5.0-alpha) – PC Launcher",
                                      style, posX, posY,
                                      frame.right - frame.left, frame.bottom - frame.top, parent, nullptr, instance,
                                      nullptr);
    if (!window) {
        return true;
    }

    LauncherState state;
    state.data = &data;
    state.target = &target;
    state.working = settings;
    state.inGame = inGame;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));

    NONCLIENTMETRICSW ncm{sizeof(NONCLIENTMETRICSW)};
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    ncm.lfMessageFont.lfHeight = -s(13);
    state.font = CreateFontIndirectW(&ncm.lfMessageFont);

    const auto makeCtrl = [&](const wchar_t* cls, const wchar_t* text, DWORD ctrlStyle, int x, int y, int w, int h,
                              int id) {
        const HWND ctrl = CreateWindowW(cls, text, WS_CHILD | WS_VISIBLE | ctrlStyle, s(x), s(y), s(w), s(h), window,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
        SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), FALSE);
        return ctrl;
    };

    state.tabs = CreateWindowW(WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, s(12), s(12), s(496),
                               s(332), window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdTabs)), instance, nullptr);
    SendMessageW(state.tabs, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), FALSE);
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    wchar_t tab0[] = L"Spieldatei-Setup";
    item.pszText = tab0;
    TabCtrl_InsertItem(state.tabs, 0, &item);
    wchar_t tab1[] = L"Optionen & Enhancements";
    item.pszText = tab1;
    TabCtrl_InsertItem(state.tabs, 1, &item);
    TabCtrl_SetCurSel(state.tabs, startOnSetupTab ? 0 : 1);

    // Reiter 1: Spieldatei-Setup
    state.setupStatus = makeCtrl(L"STATIC", L"", 0, 28, 56, 460, 24, kIdSetupStatus);
    state.setupInfo = makeCtrl(
        L"STATIC",
        L"Dieses Projekt enthält keine geschützten Spieldateien.\n"
        L"Wähle dein eigenes europäisches Garfield-PS2-Abbild (.iso oder .bin + .cue),\n"
        L"um die Daten lokal nach extracted/DATA zu entpacken.",
        0, 28, 92, 460, 64, kIdSetupInfo);
    state.extractButton = makeCtrl(L"BUTTON", L"PS2-Abbild (.iso / .bin+.cue) wählen & entpacken...", BS_PUSHBUTTON,
                                   28, 174, 340, 32, kIdExtractButton);

    // Reiter 2: Optionen & Enhancements
    state.presetLabel = makeCtrl(L"STATIC", L"1-Klick-Preset:", 0, 28, 56, 130, 22, kIdPresetLabel);
    state.presetOriginal =
        makeCtrl(L"BUTTON", L"Original PS2-Pur", BS_PUSHBUTTON, 170, 52, 150, 28, kIdPresetOriginal);
    state.presetComfort =
        makeCtrl(L"BUTTON", L"Komfort / Remaster", BS_PUSHBUTTON, 330, 52, 155, 28, kIdPresetComfort);

    state.graphicsLabel = makeCtrl(L"STATIC", L"Grafik-Stil:", 0, 28, 100, 130, 22, kIdGraphicsLabel);
    state.graphicsCombo =
        makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 170, 96, 315, 140, kIdGraphicsCombo);
    SendMessageW(state.graphicsCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Original PS2"));
    SendMessageW(state.graphicsCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"HD Remaster (MSAA, Schatten, AO)"));
    SendMessageW(state.graphicsCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"PS2 Retro CRT"));

    state.timerLabel = makeCtrl(L"STATIC", L"Haus-Timer:", 0, 28, 140, 130, 22, kIdTimerLabel);
    state.timerCombo = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 170, 136, 315, 160, kIdTimerCombo);
    SendMessageW(state.timerCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Original (8,5 Stunden)"));
    SendMessageW(state.timerCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"60 Minuten"));
    SendMessageW(state.timerCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"120 Minuten"));
    SendMessageW(state.timerCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Aus (kein Zeitlimit)"));

    state.odieLabel = makeCtrl(L"STATIC", L"Odie-Verhalten:", 0, 28, 180, 130, 22, kIdOdieLabel);
    state.odieCombo = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 170, 176, 315, 120, kIdOdieCombo);
    SendMessageW(state.odieCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Original PS2-Chaos (rempelt an)"));
    SendMessageW(state.odieCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Entschärft (hält Abstand)"));

    state.speedrunCheck =
        makeCtrl(L"BUTTON", L"Live-Speedrun-Timer oben rechts anzeigen", BS_AUTOCHECKBOX, 28, 224, 450, 24,
                 kIdSpeedrunCheck);
    state.skipCheck =
        makeCtrl(L"BUTTON", L"Launcher beim nächsten Start überspringen (F1 öffnet ihn wieder)", BS_AUTOCHECKBOX, 28,
                 256, 460, 24, kIdSkipCheck);

    // Untere Leiste
    state.startButton = makeCtrl(L"BUTTON", inGame ? L"Übernehmen" : L"Spiel starten", BS_DEFPUSHBUTTON, 268, 356, 115,
                                 30, kIdStartButton);
    state.cancelButton =
        makeCtrl(L"BUTTON", inGame ? L"Abbrechen" : L"Beenden", BS_PUSHBUTTON, 393, 356, 115, 30, kIdCancelButton);

    syncControlsFromSettings(state);
    syncDataStatus(state);
    syncTabVisibility(state);

    if (parent) {
        EnableWindow(parent, FALSE);
    }
    ShowWindow(window, SW_SHOW);
    UpdateWindow(window);

    MSG msg{};
    while (!state.closed && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (parent) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
    if (state.font) {
        DeleteObject(state.font);
    }
    DestroyWindow(window);
    if (state.accepted) {
        settings = state.working;
    }
    return state.accepted;
}

}  // namespace garfield::app

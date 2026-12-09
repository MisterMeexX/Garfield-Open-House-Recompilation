#include "launcher.h"

#include <windows.h>

#include <commdlg.h>
#include <objbase.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <array>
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

}  // namespace garfield::app

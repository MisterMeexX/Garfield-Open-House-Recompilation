#include "game/settings.h"

#include <algorithm>
#include <array>
#include <sstream>

namespace garfield::game {
namespace {

constexpr std::array<std::string_view, 4> kTimers{"original", "standard", "long", "off"};
constexpr std::array<std::string_view, 3> kGraphics{"original", "hd", "retro"};

template <typename Enum, std::size_t Size>
void read(const std::array<std::string_view, Size>& names, std::string_view value, Enum& out) {
    const auto found = std::ranges::find(names, value);
    if (found != names.end()) {
        out = static_cast<Enum>(found - names.begin());
    }
}

}  // namespace

float timerSeconds(HouseTimer timer) {
    switch (timer) {
        case HouseTimer::Original: return 30600.0F;
        case HouseTimer::Standard: return 3600.0F;
        case HouseTimer::Long: return 7200.0F;
        case HouseTimer::Off: return 0.0F;
    }
    return 0.0F;
}

void applyPresetOriginal(Settings& settings) {
    settings.graphics = Graphics::Original;
    settings.timer = HouseTimer::Original;
    settings.speedrun = false;
    settings.odieTamed = false;
}

void applyPresetComfort(Settings& settings) {
    settings.graphics = Graphics::Hd;
    settings.timer = HouseTimer::Standard;
    settings.speedrun = false;
    settings.odieTamed = true;
}

std::string writeSettings(const Settings& settings) {
    std::ostringstream out;
    out << "language " << infoOf(settings.language).code << '\n';
    out << "timer " << kTimers[static_cast<std::size_t>(settings.timer)] << '\n';
    out << "graphics " << kGraphics[static_cast<std::size_t>(settings.graphics)] << '\n';
    out << "speedrun " << (settings.speedrun ? 1 : 0) << '\n';
    out << "odie_tamed " << (settings.odieTamed ? 1 : 0) << '\n';
    out << "skip_launcher " << (settings.skipLauncher ? 1 : 0) << '\n';
    out << "music " << settings.music << '\n';
    out << "sound " << settings.sound << '\n';
    return out.str();
}

Settings parseSettings(std::string_view text) {
    Settings settings;
    std::istringstream in{std::string(text)};
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string key;
        std::string value;
        if (!(fields >> key >> value)) {
            continue;
        }
        std::istringstream number(value);
        int parsed = 0;
        const bool isNumber = static_cast<bool>(number >> parsed);
        if (key == "language") {
            settings.language = languageFromCode(value);
        } else if (key == "timer") {
            read(kTimers, value, settings.timer);
        } else if (key == "graphics") {
            read(kGraphics, value, settings.graphics);
        } else if (key == "speedrun" && isNumber) {
            settings.speedrun = parsed != 0;
        } else if (key == "odie_tamed" && isNumber) {
            settings.odieTamed = parsed != 0;
        } else if (key == "skip_launcher" && isNumber) {
            settings.skipLauncher = parsed != 0;
        } else if (key == "music" && isNumber) {
            settings.music = std::clamp(parsed, 0, kVolumeSteps);
        } else if (key == "sound" && isNumber) {
            settings.sound = std::clamp(parsed, 0, kVolumeSteps);
        }
    }
    return settings;
}

}  // namespace garfield::game

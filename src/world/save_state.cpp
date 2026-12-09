#include "world/save_state.h"

#include <sstream>

#include "core/error.h"

namespace garfield::world {
namespace {

constexpr std::string_view kHeader = "garfield-save 1";

}  // namespace

std::string writeSave(const SaveState& state) {
    std::ostringstream out;
    out.precision(9);  // float verlustfrei
    out << kHeader << '\n';
    out << "at " << state.level << ' ' << state.feet.x << ' ' << state.feet.y << ' ' << state.feet.z << '\n';
    if (state.unlockedAll) {
        out << "unlocked\n";
    }
    // Namen stehen am Zeilenende, damit sie Leerzeichen enthalten dürfen.
    for (const auto& item : state.taken) {
        out << "taken " << item.level << ' ' << item.name << '\n';
    }
    for (const auto& item : state.delivered) {
        out << "delivered " << item << '\n';
    }
    for (const auto& entry : state.chest) {
        out << "chest " << entry.chest << ' ' << entry.item << '\n';
    }
    for (const auto& item : state.dropped) {
        out << "dropped " << item.level << ' ' << item.position.x << ' ' << item.position.y << ' '
            << item.position.z << ' ' << item.name << '\n';
    }
    for (const auto& item : state.revealed) {
        out << "revealed " << item.level << ' ' << item.name << '\n';
    }
    if (state.raceWon) {
        out << "racewon\n";
    }
    if (state.aerialFixed) {
        out << "aerial\n";
    }
    if (state.arlene > 0) {
        out << "arlene " << state.arlene << '\n';
    }
    for (const auto& [name, travelled] : state.movables) {
        out << "moved " << travelled << ' ' << name << '\n';
    }
    return out.str();
}

SaveState parseSave(std::string_view text) {
    std::istringstream in{std::string(text)};
    const auto nextLine = [&in](std::string& line) {
        if (!std::getline(in, line)) {
            return false;
        }
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        return true;
    };
    std::string line;
    if (!nextLine(line) || line != kHeader) {
        throw core::FormatError("kein Spielstand");
    }
    SaveState state;
    bool placed = false;
    while (nextLine(line)) {
        if (line.empty()) {
            continue;
        }
        std::istringstream fields(line);
        std::string key;
        fields >> key;
        const auto rest = [&fields] {
            std::string value;
            std::getline(fields >> std::ws, value);
            return value;
        };
        bool ok = true;
        if (key == "at") {
            ok = static_cast<bool>(fields >> state.level >> state.feet.x >> state.feet.y >> state.feet.z);
            placed = ok;
        } else if (key == "unlocked") {
            state.unlockedAll = true;
        } else if (key == "taken" || key == "revealed") {
            SaveState::Taken item;
            ok = static_cast<bool>(fields >> item.level);
            item.name = rest();
            ok = ok && !item.name.empty();
            (key == "taken" ? state.taken : state.revealed).push_back(std::move(item));
        } else if (key == "racewon") {
            state.raceWon = true;
        } else if (key == "aerial") {
            state.aerialFixed = true;
        } else if (key == "arlene") {
            ok = static_cast<bool>(fields >> state.arlene);
        } else if (key == "delivered") {
            state.delivered.push_back(rest());
            ok = !state.delivered.back().empty();
        } else if (key == "chest") {
            std::string first;
            ok = static_cast<bool>(fields >> first);
            std::string second = rest();
            if (second.empty()) {
                state.chest.push_back({"HAbase01", std::move(first)});
            } else {
                state.chest.push_back({std::move(first), std::move(second)});
            }
        } else if (key == "dropped") {
            SaveState::Dropped item;
            ok = static_cast<bool>(fields >> item.level >> item.position.x >> item.position.y >> item.position.z);
            item.name = rest();
            ok = ok && !item.name.empty();
            state.dropped.push_back(std::move(item));
        } else if (key == "moved") {
            float travelled = 0.0F;
            ok = static_cast<bool>(fields >> travelled);
            auto name = rest();
            ok = ok && !name.empty();
            state.movables.emplace_back(std::move(name), travelled);
        } else {
            ok = false;
        }
        if (!ok) {
            throw core::FormatError("Spielstand: unlesbare Zeile \"" + line + "\"");
        }
    }
    if (!placed) {
        throw core::FormatError("Spielstand ohne Standort");
    }
    return state;
}

}  // namespace garfield::world

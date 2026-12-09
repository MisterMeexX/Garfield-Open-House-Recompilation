#pragma once

// Speedrun-Uhr: läuft ab Spielbeginn nur, während gespielt wird (nicht in Menüs, beim Laden oder
// bei verlorenem Fensterfokus) und hält für jedes Ziel die Zeit fest. Bestzeiten werden je Ziel
// und für "alles" gemerkt.

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace garfield::game {

enum class Goal { Tasks, Jigsaw, Lasagna, Everything };
inline constexpr std::size_t kGoalCount = 4;

// "mm:ss.cc", ab einer Stunde "h:mm:ss.cc".
std::string formatTime(double seconds);

struct BestTimes {
    std::array<std::optional<double>, kGoalCount> seconds;
};

std::string writeBestTimes(const BestTimes& times);
BestTimes parseBestTimes(std::string_view text);

class Speedrun {
public:
    void start() { *this = Speedrun{}; }
    // `playing` ist nur wahr, wenn die Figur gerade steuerbar ist.
    void tick(double seconds, bool playing);

    // Hält erreichte Ziele fest; Everything folgt, sobald die übrigen drei erreicht sind.
    // Rückgabe ist wahr, wenn dabei eine Bestzeit verbessert wurde.
    bool reach(bool tasks, bool jigsaw, bool lasagna, BestTimes& best);

    // Ein geladener Spielstand macht den Lauf ungültig: Er zählt nicht mehr für Bestzeiten.
    void invalidate() { valid_ = false; }
    bool valid() const { return valid_; }

    double elapsed() const { return elapsed_; }
    std::optional<double> split(Goal goal) const { return splits_[static_cast<std::size_t>(goal)]; }
    bool finished() const { return split(Goal::Everything).has_value(); }

private:
    double elapsed_ = 0.0;
    std::array<std::optional<double>, kGoalCount> splits_;
    bool valid_ = true;
};

}  // namespace garfield::game

#include "game/speedrun.h"

#include <cmath>
#include <cstdio>
#include <sstream>

namespace garfield::game {
namespace {

constexpr std::array<std::string_view, kGoalCount> kNames{"tasks", "jigsaw", "lasagna", "everything"};

}  // namespace

std::string formatTime(double seconds) {
    const auto total = static_cast<long long>(std::floor(std::max(seconds, 0.0) * 100.0 + 1.0e-6));
    const long long hundredths = total % 100;
    const long long second = total / 100 % 60;
    const long long minute = total / 6000 % 60;
    const long long hour = total / 360000;
    char text[32];
    if (hour > 0) {
        std::snprintf(text, sizeof text, "%lld:%02lld:%02lld.%02lld", hour, minute, second, hundredths);
    } else {
        std::snprintf(text, sizeof text, "%02lld:%02lld.%02lld", minute, second, hundredths);
    }
    return text;
}

std::string writeBestTimes(const BestTimes& times) {
    std::ostringstream out;
    out.precision(12);
    for (std::size_t i = 0; i < kGoalCount; ++i) {
        if (times.seconds[i]) {
            out << kNames[i] << ' ' << *times.seconds[i] << '\n';
        }
    }
    return out.str();
}

BestTimes parseBestTimes(std::string_view text) {
    BestTimes times;
    std::istringstream in{std::string(text)};
    std::string name;
    double seconds = 0.0;
    while (in >> name >> seconds) {
        for (std::size_t i = 0; i < kGoalCount; ++i) {
            if (kNames[i] == name && seconds > 0.0) {
                times.seconds[i] = seconds;
            }
        }
    }
    return times;
}

void Speedrun::tick(double seconds, bool playing) {
    if (playing && !finished()) {
        elapsed_ += seconds;
    }
}

bool Speedrun::reach(bool tasks, bool jigsaw, bool lasagna, BestTimes& best) {
    bool improved = false;
    const auto record = [&](Goal goal, bool reached) {
        const auto index = static_cast<std::size_t>(goal);
        if (!reached || splits_[index]) {
            return;
        }
        splits_[index] = elapsed_;
        if (valid_ && (!best.seconds[index] || elapsed_ < *best.seconds[index])) {
            best.seconds[index] = elapsed_;
            improved = true;
        }
    };
    record(Goal::Tasks, tasks);
    record(Goal::Jigsaw, jigsaw);
    record(Goal::Lasagna, lasagna);
    record(Goal::Everything, split(Goal::Tasks) && split(Goal::Jigsaw) && split(Goal::Lasagna));
    return improved;
}

}  // namespace garfield::game

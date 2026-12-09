#include "world/arlene.h"

#include <algorithm>
#include <array>

#include "core/text.h"

namespace garfield::world {
namespace {

struct Bunch {
    std::string_view prefix;
    int count;
};

constexpr std::array<Bunch, ArleneQuest::kStages> kBunches{{{"FGdaff0", 3}, {"FGrose0", 4}, {"FGorch0", 5}}};

std::vector<std::string> flowersOf(int stage) {
    std::vector<std::string> flowers;
    const auto& bunch = kBunches[static_cast<std::size_t>(stage)];
    for (int i = 1; i <= bunch.count; ++i) {
        flowers.push_back(std::string(bunch.prefix) + std::to_string(i));
    }
    return flowers;
}

}  // namespace

std::vector<std::string> ArleneQuest::wanted() const {
    return done() ? std::vector<std::string>{} : flowersOf(stage_);
}

bool ArleneQuest::handOver(const std::function<bool(std::string_view)>& holds) {
    const auto flowers = wanted();
    if (flowers.empty() || !std::ranges::all_of(flowers, [&holds](const std::string& f) { return holds(f); })) {
        return false;
    }
    ++stage_;
    return true;
}

bool ArleneQuest::hasReceived(std::string_view flower) const {
    for (int stage = 0; stage < stage_; ++stage) {
        for (const auto& name : flowersOf(stage)) {
            if (core::equalsIgnoreCase(name, flower)) {
                return true;
            }
        }
    }
    return false;
}

void ArleneQuest::setStage(int stage) { stage_ = std::clamp(stage, 0, kStages); }

}  // namespace garfield::world

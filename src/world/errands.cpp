#include "world/errands.h"

#include <algorithm>
#include <cmath>

#include "core/text.h"

namespace garfield::world {
namespace {

// Reichweiten ohne RADIUS in den Daten und die zulässige Höhe sind selbst gewählt. Regale liegen
// bis gut 2700 über dem Boden, das nächste Stockwerk über 4000.
constexpr float kDefaultRadius = 1000.0F;
constexpr float kBelow = 1000.0F;
constexpr float kAbove = 3200.0F;

// Je Gegenstand der erste Platz, damit doppelte Räume nur einmal zählen.
bool isFirstOfItem(const std::vector<ReturnSpot>& spots, std::size_t index) {
    return std::none_of(spots.begin(), spots.begin() + static_cast<std::ptrdiff_t>(index),
                        [&](const ReturnSpot& other) { return core::equalsIgnoreCase(other.item, spots[index].item); });
}

}  // namespace

std::vector<ReturnSpot> findReturnSpots(const Level& level) {
    std::vector<ReturnSpot> spots;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto placement = level.placement(level.instance(i).object);
        const auto item = placement.source->text("COLLECT");
        if (placement.type != "AI_RETURN" || !item || item->empty() || !placement.position) {
            continue;
        }
        spots.push_back({std::string(placement.name), std::string(*item), level.descriptor().id, i,
                         *placement.position, placement.source->number("RADIUS").value_or(kDefaultRadius),
                         std::string(placement.file)});
    }
    return spots;
}

Errands::Errands(std::vector<ReturnSpot> spots) : spots_(std::move(spots)), filled_(spots_.size()) {}

bool Errands::wants(std::string_view item) const {
    return std::ranges::any_of(spots_,
                               [item](const ReturnSpot& spot) { return core::equalsIgnoreCase(spot.item, item); });
}

bool Errands::delivered(std::string_view item) const {
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        if (filled_[i] && core::equalsIgnoreCase(spots_[i].item, item)) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> Errands::deliver(int level, core::Vec3 feet,
                                          const std::function<bool(std::string_view)>& carries) {
    std::vector<std::string> done;
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        const auto& spot = spots_[i];
        const core::Vec3 offset = spot.position - feet;
        if (filled_[i] || spot.level != level || std::hypot(offset.x, offset.z) > spot.radius ||
            offset.y < -kBelow || offset.y > kAbove || !carries(spot.item)) {
            continue;
        }
        fill(spot.item);
        done.push_back(spot.item);
    }
    return done;
}

void Errands::fill(std::string_view item) {
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        if (core::equalsIgnoreCase(spots_[i].item, item)) {
            filled_[i] = true;
        }
    }
}

std::size_t Errands::total() const {
    std::size_t count = 0;
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        count += isFirstOfItem(spots_, i) ? 1 : 0;
    }
    return count;
}

std::size_t Errands::done() const {
    std::size_t count = 0;
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        count += filled_[i] && isFirstOfItem(spots_, i) ? 1 : 0;
    }
    return count;
}

}  // namespace garfield::world

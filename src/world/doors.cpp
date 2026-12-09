#include "world/doors.h"

#include <algorithm>
#include <cmath>

namespace garfield::world {
namespace {

using core::Vec3;

constexpr float kVerticalAxis = 2.0F;    // AXIS: 1 = X, 2 = Y, 3 = Z
constexpr float kHalfThickness = 60.0F;  // Türblatt ohne Klinken
constexpr float kOpenSeconds = 0.6F;
constexpr float kUseReach = 1500.0F;
constexpr float kUseCone = 0.3F;         // Kosinus des halben Blickwinkels
constexpr float kSameOpening = 900.0F;   // näher beieinander liegende Türmitten sind ein Flügel

// Liegende Klappen (Gefriertruhe) und Türen, die an einem Auslöser hängen, bleiben unbeweglich.
bool isDoor(const Placement& placement) {
    // AI_OPENER (Hauswirtschaftsraum: Schranktüren, Waschmaschine, Trockner) ist eine frei bedienbare Tür
    // mit Öffnungswinkel SWING und Seite DIR.
    if (placement.type == "AI_LOCKEDDOOR" || placement.type == "AI_OPENER") {
        return true;
    }
    return placement.type == "AI_DOOR" && placement.source->text("FREE") == "TRUE" &&
           placement.source->number("AXIS") == kVerticalAxis;
}

Vec3 middle(const DoorCopy& door) { return (door.hinge + door.tip) * 0.5F; }

Vec3 swungTip(const DoorCopy& door, float openness) {
    const core::Transform turn(door.swingDegrees * openness, {});
    return door.hinge + turn.direction(door.tip - door.hinge);
}

// Liegt `point` auf der Seite der Tür, von der sie beim Öffnen weg schwingt?
bool swingsAway(const DoorCopy& door, Vec3 point) {
    const Vec3 closed = door.tip - door.hinge;
    const Vec3 opened = swungTip(door, 1.0F) - door.hinge;
    // Nur der Anteil quer zur geschlossenen Tür bestimmt die Seite.
    const Vec3 across = opened - closed * (core::dot(opened, closed) / core::dot(closed, closed));
    return core::dot(across, point - door.hinge) < 0.0F;
}

}  // namespace

std::vector<DoorCopy> findDoors(const Level& level) {
    std::vector<DoorCopy> doors;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto placement = level.placement(level.instance(i).object);
        if (!isDoor(placement)) {
            continue;
        }
        const Box box = level.instanceLocalBounds(i);
        const Vec3 low = box.center - box.halfExtent;
        const Vec3 high = box.center + box.halfExtent;
        const float edgeX = std::abs(low.x) > std::abs(high.x) ? low.x : high.x;
        const float edgeZ = std::abs(low.z) > std::abs(high.z) ? low.z : high.z;

        DoorCopy door;
        door.name = placement.name;
        door.level = level.descriptor().id;
        door.instance = i;
        door.hinge = level.instancePoint(i, {});
        door.tip = std::abs(edgeX) >= std::abs(edgeZ) ? level.instancePoint(i, {edgeX, 0.0F, 0.0F})
                                                       : level.instancePoint(i, {0.0F, 0.0F, edgeZ});
        door.bottom = level.instancePoint(i, {0.0F, low.y, 0.0F}).y;
        door.top = level.instancePoint(i, {0.0F, high.y, 0.0F}).y;
        if (placement.type == "AI_OPENER") {
            // DIR 1 öffnet wie die Türen mit positivem DIR, DIR 0 spiegelbildlich (linker Flügel).
            door.swingDegrees = (placement.source->number("DIR").value_or(1.0F) > 0.5F ? 1.0F : -1.0F) *
                                placement.source->number("SWING").value_or(90.0F);
        } else {
            door.swingDegrees = placement.source->number("DIR").value_or(1.0F) *
                                placement.source->number("MAX").value_or(90.0F);
        }
        door.latches = placement.type == "AI_DOOR";
        doors.push_back(std::move(door));
    }
    return doors;
}

DoorSet::DoorSet(std::vector<DoorCopy> copies) : copies_(std::move(copies)) {
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        const auto& door = copies_[i];
        auto group = std::ranges::find(groups_, door.name, &Group::name);
        if (group == groups_.end()) {
            groups_.push_back({door.name});
            group = groups_.end() - 1;
        }
        const auto groupIndex = static_cast<std::size_t>(group - groups_.begin());
        group->latches = group->latches || door.latches;

        const auto leaf = std::ranges::find_if(leaves_, [&](const Leaf& other) {
            const Vec3 apart = middle(copies_[other.copies.front()]) - middle(door);
            return other.group == groupIndex && std::sqrt(core::dot(apart, apart)) < kSameOpening;
        });
        if (leaf == leaves_.end()) {
            leafOf_.push_back(leaves_.size());
            leaves_.push_back({groupIndex, {i}, i});
        } else {
            leafOf_.push_back(static_cast<std::size_t>(leaf - leaves_.begin()));
            leaf->copies.push_back(i);
        }
    }
}

Panel DoorSet::panel(std::size_t copy, float openness) const {
    const auto& door = copies_[copy];
    return {door.hinge, swungTip(door, openness), door.bottom, door.top, kHalfThickness};
}

void DoorSet::chooseViews(std::size_t group, Vec3 feet) {
    bool anyAway = false;
    for (auto& leaf : leaves_) {
        if (leaf.group != group) {
            continue;
        }
        const auto away = std::ranges::find_if(
            leaf.copies, [&](std::size_t copy) { return swingsAway(copies_[copy], feet); });
        leaf.moves = away != leaf.copies.end();
        leaf.active = leaf.moves ? *away : leaf.copies.front();
        anyAway = anyAway || leaf.moves;
    }
    if (!anyAway) {
        for (auto& leaf : leaves_) {
            leaf.moves = leaf.moves || leaf.group == group;
        }
    }
}

DoorAction DoorSet::use(Vec3 feet, Vec3 facing) {
    const float facingLength = std::hypot(facing.x, facing.z);
    if (facingLength <= 0.0F) {
        return {};
    }
    const WalkerSettings figure;
    float nearest = kUseReach;
    Group* chosen = nullptr;
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        Group& group = groups_[leaves_[leafOf_[i]].group];
        const auto pose = this->pose(i);
        if (!pose.present || copies_[i].bottom > feet.y + figure.height || copies_[i].top < feet.y) {
            continue;
        }
        // Auch die geschlossene Lage zählt, damit man eine offene Tür vom Durchgang aus schließen kann.
        for (const float openness : {0.0F, opennessOf(leaves_[leafOf_[i]])}) {
            const Vec3 point = closestOnPanel(panel(i, openness), feet);
            const float dx = point.x - feet.x;
            const float dz = point.z - feet.z;
            const float distance = std::hypot(dx, dz);
            const bool ahead = dx * facing.x + dz * facing.z >= kUseCone * distance * facingLength;
            if (distance < nearest && ahead) {
                nearest = distance;
                chosen = &group;
            }
        }
    }
    if (!chosen) {
        return {};
    }
    if (chosen->locked && !chosen->opening) {
        return {chosen->name, true};
    }

    if (chosen->openness <= 0.0F) {
        chooseViews(static_cast<std::size_t>(chosen - groups_.data()), feet);
    }
    chosen->opening = !chosen->opening;
    return {chosen->name, false};
}

void DoorSet::setLocked(std::string_view name, bool locked) {
    const auto group = std::ranges::find(groups_, name, &Group::name);
    if (group != groups_.end()) {
        group->locked = locked;
    }
}

void DoorSet::unlockAll() {
    for (auto& group : groups_) {
        group.locked = false;
    }
}

bool DoorSet::isLocked(std::string_view name) const {
    const auto group = std::ranges::find(groups_, name, &Group::name);
    return group != groups_.end() && group->locked;
}

void DoorSet::update(float seconds, Vec3 feet, const WalkerSettings& settings) {
    for (std::size_t g = 0; g < groups_.size(); ++g) {
        Group& group = groups_[g];
        const float step = seconds / kOpenSeconds;
        const float next = std::clamp(group.openness + (group.opening ? step : -step), 0.0F, 1.0F);
        if (next == group.openness) {
            continue;
        }
        const bool blocked = std::ranges::any_of(leaves_, [&](const Leaf& leaf) {
            if (leaf.group != g || !leaf.moves) {
                return false;
            }
            const Vec3 now = panelPush(panel(leaf.active, group.openness), feet, settings);
            const Vec3 then = panelPush(panel(leaf.active, next), feet, settings);
            return core::dot(then, then) > core::dot(now, now) + 1.0F;
        });
        if (!blocked) {
            if (next == 0.0F && group.latches) {
                ++latched_;
            }
            group.openness = next;
        }
    }
}

bool DoorSet::contains(std::string_view name) const {
    return std::ranges::find(groups_, name, &Group::name) != groups_.end();
}

float DoorSet::openness(std::string_view name) const {
    const auto group = std::ranges::find(groups_, name, &Group::name);
    return group == groups_.end() ? 1.0F : group->openness;
}

DoorPose DoorSet::pose(std::size_t copy) const {
    const Leaf& leaf = leaves_[leafOf_.at(copy)];
    const float openness = opennessOf(leaf);
    if (openness <= 0.0F) {
        return {};
    }
    return {copies_[copy].swingDegrees * openness, copy == leaf.active};
}

std::vector<Panel> DoorSet::panels() const {
    std::vector<Panel> result;
    result.reserve(copies_.size());
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        if (pose(i).present) {
            result.push_back(panel(i, opennessOf(leaves_[leafOf_[i]])));
        }
    }
    return result;
}

}  // namespace garfield::world

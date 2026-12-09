#include "world/pickups.h"

#include <string_view>

#include "core/text.h"

namespace garfield::world {
namespace {

std::optional<PickupKind> kindOf(std::string_view type) {
    if (type == "AI_KEY") {
        return PickupKind::Key;
    }
    if (type == "AI_JIGSAWPIECE") {
        return PickupKind::JigsawPiece;
    }
    if (type == "COLLECTABLE" || type == "AI_COLLECTGEN" || type == "SCRIPT_COLLECT") {
        return PickupKind::Item;
    }
    if (type == "AI_ROBOT") {
        return PickupKind::Windup;
    }
    if (type == "AI_ARLENEFLOWER") {
        return PickupKind::Flower;
    }
    return std::nullopt;
}

std::optional<core::Vec3> checkpoint(const Level& level, std::optional<std::string_view> name) {
    for (std::size_t i = 0; name && !name->empty() && i < level.objectCount(); ++i) {
        const auto placement = level.placement(i);
        if (placement.type == "CHECKPOINT" && placement.name == *name) {
            return placement.position;
        }
    }
    return std::nullopt;
}

}  // namespace

std::vector<Pickup> findPickups(const Level& level) {
    std::vector<Pickup> pickups;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto placement = level.placement(level.instance(i).object);
        const auto plain = kindOf(placement.type);
        if (!plain) {
            continue;
        }
        const bool generated = placement.type == "AI_COLLECTGEN";
        const auto kind = core::equalsIgnoreCase(placement.name, "FGnermal") ? PickupKind::Parcel : *plain;
        const auto name = generated ? placement.source->text("COLLECT").value_or(std::string_view{}) : placement.name;
        pickups.push_back({kind, std::string(name), level.descriptor().id, i, level.instancePoint(i, {}),
                           checkpoint(level, placement.source->text("PLAY")), generated,
                           placement.type == "SCRIPT_COLLECT",
                           static_cast<int>(placement.source->number("TYPE").value_or(0.0F))});
    }
    return pickups;
}

}  // namespace garfield::world

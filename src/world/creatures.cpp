#include "world/creatures.h"

#include <optional>

#include "core/text.h"

namespace garfield::world {

namespace {

// Das Programm setzt Nermal 1400 Einheiten entlang der X-Achse neben den Briefkasten (0x3BB69C).
constexpr float kNermalBeside = 1400.0F;

}  // namespace

std::string_view creatureFile(CreatureKind kind) {
    switch (kind) {
        case CreatureKind::Spider: return "spider/spididle.rws";
        case CreatureKind::Arlene: return "arlene/idle1.rws";
        case CreatureKind::Nermal: return "nermal/idle.rws";
        case CreatureKind::Odie: return "ode/idle_1.rws";
        case CreatureKind::Clive: return {};  // unsichtbarer Freund, ohne Modell
    }
    return {};
}

std::vector<Creature> findCreatures(const Level& level) {
    std::vector<Creature> creatures;
    for (std::size_t i = 0; i < level.objectCount(); ++i) {
        const auto placement = level.placement(i);
        if (!placement.position) {
            continue;
        }
        std::optional<CreatureKind> kind;
        core::Vec3 position = *placement.position;
        const float yaw = placement.localRotation.value_or(core::Vec3{}).y + placement.rootYawDegrees;
        const auto className = placement.source->text("CLASSNAME");
        if (className && core::equalsIgnoreCase(*className, "AI_MAILBOX")) {
            const core::Transform turn(yaw, {});
            creatures.push_back({"Nermal", CreatureKind::Nermal, level.descriptor().id,
                                 position + turn.direction({kNermalBeside, 0.0F, 0.0F}), yaw});
            continue;
        }
        float web = 0.0F;
        if (placement.type == "AI_WALKSPIDER") {
            kind = CreatureKind::Spider;
        } else if (placement.type == "AI_DROPSPIDER") {
            // Hängt am Faden: unten angekommen ist sie WEBLEN unter ihrem Ankerpunkt.
            kind = CreatureKind::Spider;
            web = placement.source->number("WEBLEN").value_or(0.0F);
            position.y -= web;
        } else if (className && core::equalsIgnoreCase(*className, "FGarlene")) {
            kind = CreatureKind::Arlene;
        }
        if (kind) {
            creatures.push_back({std::string(placement.name), *kind, level.descriptor().id, position, yaw, web});
        }
    }
    if (const auto start = level.odieStart()) {
        creatures.push_back({"Odie", CreatureKind::Odie, level.descriptor().id, *start, 0.0F});
    }
    return creatures;
}

}  // namespace garfield::world

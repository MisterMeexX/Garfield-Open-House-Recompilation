#pragma once

// Andere Figuren an ihrem Platz: Spinnen (AI_WALKSPIDER, AI_DROPSPIDER) und Arlene aus den
// Leveldaten, außerdem Nermal, den das Programm am Briefkasten (AI_MAILBOX) erzeugt, und Odie, den es
// in manchen Leveln an festen Plätzen erzeugt (LevelDescriptor::odieStart).

#include <string>
#include <string_view>
#include <vector>

#include "core/math.h"
#include "world/level.h"

namespace garfield::world {

enum class CreatureKind { Spider, Arlene, Nermal, Odie, Clive };

// Datei im Level-Archiv mit Modell und Ruhebewegung.
std::string_view creatureFile(CreatureKind kind);

struct Creature {
    std::string name;
    CreatureKind kind = CreatureKind::Spider;
    int level = 0;
    core::Vec3 position;      // Ursprung des Modells in Weltkoordinaten
    float yawDegrees = 0.0F;  // einschließlich Root-Node
    float web = 0.0F;         // Fadenlänge einer Hängespinne; position ist ihr tiefster Punkt
};

std::vector<Creature> findCreatures(const Level& level);

}  // namespace garfield::world

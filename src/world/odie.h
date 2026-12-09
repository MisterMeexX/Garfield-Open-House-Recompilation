#pragma once

// Odie (AI_ODE) nach dem Programm der Disc: Zustandsautomat aus 0x3983D0 ff. Das Programm rechnet in
// Bildern (PAL, 50 je Sekunde) und in Einheiten je Millisekunde; hier wird beides umgerechnet.
//
// Die Zustände Schnuppern, Fußspur und Fressen (3, 4, 5) gehören zu Spuren und Futter, die dieser
// Nachbau nicht hat; sie fehlen daher.

#include <cstdint>
#include <span>

#include "core/math.h"
#include "world/collision_world.h"
#include "world/creatures.h"
#include "world/walker.h"

namespace garfield::world {

enum class OdieState { Idle, Walking, Running, Following, Turning, Kicked };
enum class OdieEvent { Bumped, Kicked };

struct Odie {
    Creature creature;  // aktueller Ort und Blickrichtung
    core::Vec3 home;
    Walker walker;
    OdieState state = OdieState::Idle;
    int frames = 0;    // Rest des Zustands in Bildern (Drehen, Tritt)
    int cooldown = 0;  // Bilder, in denen er nicht von sich aus losläuft
    int turnSign = 1;
    core::Vec3 away;  // Richtung des Tritts
    float carry = 0.0F;
    std::uint32_t seed = 1;
};

inline constexpr float kOdieFrame = 0.02F;  // ein Bild des Originals

// Stellt Odie auf den Boden unter `start`; false, wenn dort keiner ist.
bool placeOdie(Odie& odie, const CollisionWorld& world, core::Vec3 start, std::uint32_t seed);

// Schreibt Odie um `seconds` fort. `player` ist der Standort der Figur, wenn sie im selben Level steht
// (sonst bleibt Odie stehen). Rückgabe ist wahr, wenn er die Figur angerempelt hat (bei `tamed` bleibt
// Odie auf Abstand und rempelt nie).
bool updateOdie(Odie& odie, const CollisionWorld& world, const core::Vec3* player,
                std::span<const Panel> panels, float seconds, bool tamed = false);

// Tritt nach Odie, wenn er vor der Figur (bei `feet`, Blick `facing`) steht; wahr bei Treffer.
bool kickOdie(Odie& odie, core::Vec3 feet, core::Vec3 facing);

}  // namespace garfield::world
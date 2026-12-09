#pragma once

// Gegenstände, die die Figur im Vorbeigehen mitnimmt: Schlüssel (AI_KEY), Puzzleteile
// (AI_JIGSAWPIECE), Dinge, die an ihren Platz gehören (COLLECTABLE, AI_COLLECTGEN, Belohnungen) und
// Arlenes Blumen (AI_ARLENEFLOWER) und die Aufziehfiguren auf dem Dachboden (AI_ROBOT).

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "core/math.h"
#include "world/level.h"

namespace garfield::world {

// Parcel: das Päckchen am Briefkasten; sein Aufheben lässt Nermal erscheinen (0x3BB5A0).
enum class PickupKind { Key, JigsawPiece, Item, Flower, Windup, Parcel };

// Ein Gegenstand in Weltkoordinaten.
struct Pickup {
    PickupKind kind = PickupKind::Key;
    std::string name;  // bei Item der Name aus collect.txt
    int level = 0;
    std::size_t instance = 0;  // Index für Level::instanceTriangles()
    core::Vec3 position;
    std::optional<core::Vec3> play;  // PLAY-Punkt davor, nur bei Schlüsseln
    bool generated = false;          // erscheint erst, wenn die Figur ihren Spender benutzt
    bool reward = false;             // erscheint erst als Lohn für eine erfüllte Bitte
    int type = 0;                    // Aufziehfigur: 0 Roboter, 1 Fahrzeug, 2 Monster
};

// Alle Gegenstände eines Levels mit Modell, in der Reihenfolge ihrer Instanzen.
std::vector<Pickup> findPickups(const Level& level);

}  // namespace garfield::world

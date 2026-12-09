#pragma once

// Bewegliche Dekoration, die nichts bewirkt und nicht kollidiert: die Zeiger der Uhr (AI_hourhand,
// AI_minutehand) und Dinge, die leicht schwanken (AI_rocker: Pflanzen, Jalousien). Jedes Stück dreht
// sich um eine Achse durch den Ursprung seines Modells; Achse und Drehpunkt liegen in Weltkoordinaten
// und gehen damit durch den Root-Transform des Levels.

#include <cstddef>
#include <string>
#include <vector>

#include "core/math.h"
#include "world/level.h"

namespace garfield::world {

enum class DecorKind { HourHand, MinuteHand, Sway, ChestLid, Picture };

struct DecorCopy {
    std::string name;
    DecorKind kind = DecorKind::Sway;
    int level = 0;
    std::size_t instance = 0;  // Index für Level::instanceTriangles()
    core::Vec3 pivot;          // Ursprung des Modells
    core::Vec3 axis;           // Drehachse, Länge 1 (die z-Achse des Modells)
    float phase = 0.0F;        // Versatz des Schwankens in Sekunden, je Name verschieden
    float openDegrees = 0.0F;  // Truhendeckel: Winkel des ganz geöffneten Deckels (mit Vorzeichen)
};

// Alle solchen Stücke eines Levels mit Modell, in der Reihenfolge der Instanzen.
std::vector<DecorCopy> findDecor(const Level& level);

// Drehwinkel in Grad nach `seconds` Spielzeit; `openness` (0 bis 1) gilt nur für Truhendeckel. Die Zeiger gehen wie eine echte Uhr (Stunde in zwölf
// Stunden, Minute in einer); die übrigen schwanken um höchstens zwei Grad. Beides ist selbst gewählt,
// das Programm liefert dafür nur die Klassen und die Zeigerpositionen im Ausgangszustand.
float decorAngle(const DecorCopy& copy, float seconds, float openness = 0.0F);

}  // namespace garfield::world
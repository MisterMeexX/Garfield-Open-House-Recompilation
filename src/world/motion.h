#pragma once

// Bewegung der Spinnen und Aufziehfiguren. Das Originalprogramm wurde dafür nicht ausgewertet:
// Die Leveldaten geben Startplätze (und die Fadenlänge) vor, die Muster hier sind selbst gewählt.

#include <cstddef>

#include "core/math.h"
#include "world/creatures.h"

namespace garfield::world {

// Versatz einer Aufziehfigur gegenüber ihrem Platz: ein Kreis, je nach Art unterschiedlich flott.
// `type` ist TYPE aus den Daten, `phase` unterscheidet die einzelnen Figuren.
core::Vec3 windupOffset(int type, std::size_t phase, float seconds);

struct Spider {
    Creature creature;  // aktueller Ort; wird bewegt
    core::Vec3 home;
    core::Vec3 knock{};
    float stunSeconds = 0.0F;
    bool gone = false;  // weggesaugt
};

// Läuferinnen kreisen um ihren Platz und kommen heran, wenn die Figur nahe ist; Hängespinnen
// pendeln an ihrem Faden auf und ab. `prey` ist die Figur, wenn sie im selben Level ist.
void moveSpider(Spider& spider, const core::Vec3* prey, std::size_t phase, float seconds, float elapsed);

// Berührt die Spinne eine Figur, die mit den Füßen bei `feet` steht?
bool spiderTouches(const Spider& spider, core::Vec3 feet, float height);

// Stößt eine Spinne vor der Figur weg und betäubt sie kurzzeitig.
bool kickSpider(Spider& spider, core::Vec3 feet, core::Vec3 facing);

}  // namespace garfield::world

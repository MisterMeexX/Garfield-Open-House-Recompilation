#pragma once

// Aufräumen: Jedes AI_RETURN ist der Platz eines Gegenstands (COLLECT). Wer den Gegenstand trägt
// und an den Platz kommt, stellt ihn zurück; erst dann ist dessen Modell zu sehen.

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "core/math.h"
#include "world/level.h"

namespace garfield::world {

struct ReturnSpot {
    std::string name;
    std::string item;  // Name aus collect.txt
    int level = 0;
    std::size_t instance = 0;  // Index für Level::instanceTriangles()
    core::Vec3 position;
    float radius = 0.0F;  // waagerechte Reichweite zum Ablegen
    std::string room;     // Objektdatei, z. B. "kitchen/kitchen.ape"
};

// Alle Plätze eines Levels mit Modell, in der Reihenfolge ihrer Instanzen.
std::vector<ReturnSpot> findReturnSpots(const Level& level);

// Welche Plätze schon gefüllt sind. Manche Räume liegen in zwei Leveln; alle Plätze desselben
// Gegenstands werden deshalb gemeinsam gefüllt und zählen als eine Aufgabe.
class Errands {
public:
    explicit Errands(std::vector<ReturnSpot> spots = {});

    const std::vector<ReturnSpot>& spots() const { return spots_; }
    bool isFilled(std::size_t spot) const { return filled_.at(spot); }
    bool wants(std::string_view item) const;      // gibt es einen Platz dafür?
    bool delivered(std::string_view item) const;  // steht er schon dort?

    // Stellt ab, was die Figur trägt und hier loswird. Rückgabe sind die abgelegten Gegenstände.
    std::vector<std::string> deliver(int level, core::Vec3 feet,
                                     const std::function<bool(std::string_view)>& carries);

    void fill(std::string_view item);  // alle Plätze dieses Gegenstands, etwa aus einem Spielstand

    std::size_t total() const;  // Zahl der Aufgaben
    std::size_t done() const;

private:
    std::vector<ReturnSpot> spots_;
    std::vector<bool> filled_;
};

}  // namespace garfield::world

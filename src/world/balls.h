#pragma once

// Bälle (AI_BALL, Modell ai/bball.rws): Sie liegen am Boden und rollen, wenn die Figur sie anläuft. Das
// Programm führt dafür eine Masse (MASS); Rollverhalten, Reibung und Rückprall sind hier selbst gewählt.

#include <cstddef>
#include <string>
#include <vector>

#include "core/math.h"
#include "world/collision_world.h"
#include "world/level.h"
#include "world/walker.h"

namespace garfield::world {

struct BallCopy {
    std::string name;
    int level = 0;
    std::size_t instance = 0;  // Index für Level::instanceTriangles()
    core::Vec3 center;         // Mitte in Ausgangslage, Weltkoordinaten
    float radius = 0.0F;
    float mass = 1.0F;
};

// Alle Bälle eines Levels mit Modell, in der Reihenfolge der Instanzen.
std::vector<BallCopy> findBalls(const Level& level);

class BallSet {
public:
    explicit BallSet(std::vector<BallCopy> copies = {});

    const std::vector<BallCopy>& copies() const { return copies_; }
    // Verschiebung der Mitte gegenüber der Ausgangslage.
    core::Vec3 offset(std::size_t copy) const;
    // Die Mitte jetzt.
    core::Vec3 center(std::size_t copy) const { return copies_.at(copy).center + offset(copy); }

    // Schreibt die Bälle von ``level`` fort; ``feet`` und ``velocity`` sind Standort und Wunschgeschwindigkeit der
    // Figur (nur waagerecht), die Bälle anstößt, wenn sie dagegenläuft.
    void update(float seconds, int level, const CollisionWorld& world, core::Vec3 feet, core::Vec3 velocity,
                const WalkerSettings& settings);

private:
    struct State {
        core::Vec3 position;  // Mitte
        core::Vec3 velocity;
    };
    std::vector<BallCopy> copies_;
    std::vector<State> states_;
};

}  // namespace garfield::world
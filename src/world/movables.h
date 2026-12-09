#pragma once

// Bewegliches: Dinge zum Schieben (AI_PUSH, AI_CHAIR: AXIS, DIST) und Schubladen (AI_DRAWER:
// SLIDE, SPEED). Beide sind feste Quader, auf denen die Figur auch stehen kann.

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/math.h"
#include "world/level.h"
#include "world/walker.h"

namespace garfield::world {

enum class MovableKind { Push, Drawer };

struct MovableCopy {
    std::string name;
    MovableKind kind = MovableKind::Push;
    int level = 0;
    std::size_t instance = 0;  // Index für Level::instanceTriangles()
    Box box;                   // Hülle in Ausgangslage, in Weltkoordinaten
    core::Vec3 direction;      // waagerecht, Länge 1
    float travel = 0.0F;       // DIST bzw. SLIDE
    float speed = 0.0F;
};

// Alles Bewegliche eines Levels mit Modell, in der Reihenfolge der Instanzen.
std::vector<MovableCopy> findMovables(const Level& level);

// Zustand alles Beweglichen. Gleichnamige Einträge zweier Level sind dasselbe Ding.
class MovableSet {
public:
    explicit MovableSet(std::vector<MovableCopy> copies = {});

    std::span<const MovableCopy> copies() const { return copies_; }
    core::Vec3 offset(std::size_t copy) const;  // Verschiebung gegenüber der Ausgangslage
    // Die Quader eines Levels in ihrer jetzigen Lage.
    std::vector<Box> boxes(int level) const;

    // Schiebt, wogegen die Figur mit `velocity` läuft, und bewegt die Schubladen weiter.
    void update(float seconds, int level, core::Vec3 feet, core::Vec3 velocity, const WalkerSettings& settings);
    // Zieht die Schublade vor der Figur auf bzw. schiebt sie zu; false, wenn dort keine ist.
    bool use(int level, core::Vec3 feet, core::Vec3 facing);
    // Ob die zuletzt bediente Schublade aufgezogen (true) oder zugeschoben wurde.
    bool lastUseOpened() const { return lastUseOpened_; }
    // Ob die Figur beim letzten update etwas geschoben hat (Kisten, Stuhl).
    bool pushing() const { return pushing_; }

    // Zurückgelegte Wege aller bewegten Dinge, für den Spielstand.
    std::vector<std::pair<std::string, float>> travelled() const;
    void setTravelled(std::string_view name, float distance);  // Unbekanntes wird übergangen.

private:
    struct State {
        std::string name;
        float travelled = 0.0F;
        bool opening = false;
    };

    std::vector<MovableCopy> copies_;
    std::vector<std::size_t> stateOf_;  // je Eintrag in copies_
    std::vector<State> states_;
    bool lastUseOpened_ = false;
    bool pushing_ = false;
};

}  // namespace garfield::world

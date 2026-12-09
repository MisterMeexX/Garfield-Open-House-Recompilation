#pragma once

// Bewegung einer Figur auf dem Kollisionsmesh: Wände, Böden, Treppen, Schwerkraft, Sprung.

#include <span>

#include "core/math.h"
#include "world/collision_world.h"

namespace garfield::world {

// Maße in Welteinheiten. Garfields Modell ist etwa 800 hoch; die übrigen Werte sind selbst
// gewählt und nicht dem Spiel entnommen.
struct WalkerSettings {
    float radius = 250.0F;
    float height = 900.0F;
    float eyeHeight = 800.0F;
    float stepHeight = 480.0F;  // ohne Sprung; die Treppenstufen der Meshes sind bis 457 hoch
    float gravity = 9000.0F;
    float jumpSpeed = 3800.0F;
};

struct Walker {
    core::Vec3 feet;
    float verticalSpeed = 0.0F;
    bool grounded = false;
};

// Senkrecht stehende, bewegliche Fläche (Türblatt) von `start` nach `end`.
struct Panel {
    core::Vec3 start;
    core::Vec3 end;
    float bottom = 0.0F;
    float top = 0.0F;
    float halfThickness = 0.0F;
};

// Der Punkt der Fläche, der `point` waagerecht am nächsten liegt (auf der Höhe von `point`).
core::Vec3 closestOnPanel(const Panel& panel, core::Vec3 point);
// Waagerechte Verschiebung, die eine Figur bei `feet` aus der Fläche löst; null, wenn sie frei steht.
core::Vec3 panelPush(const Panel& panel, core::Vec3 feet, const WalkerSettings& settings);

// Schneidet die Strecke das Türblatt? Seine Dicke zählt dabei nicht.
bool panelBlocks(const Panel& panel, core::Vec3 from, core::Vec3 to);

// `boxes` sind achsparallele feste Quader (Kisten, Schubladen); sie werden nicht von selbst erstiegen.
// `velocity` ist die gewünschte waagerechte Geschwindigkeit (Y wird ignoriert).
void moveWalker(Walker& walker, const CollisionWorld& world, core::Vec3 velocity, bool jump, float seconds,
                const WalkerSettings& settings = {}, std::span<const Panel> panels = {},
                std::span<const Box> boxes = {});

}  // namespace garfield::world

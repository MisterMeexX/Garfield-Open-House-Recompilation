#pragma once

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

// Eine Raum- oder Schranktür, wie ein Level sie beschreibt, in Weltkoordinaten.
struct DoorCopy {
    std::string name;
    int level = 0;
    std::size_t instance = 0;  // Index für Level::instanceTriangles()
    core::Vec3 hinge;          // Drehachse (POS)
    core::Vec3 tip;            // freie Kante der geschlossenen Tür
    float bottom = 0.0F;
    float top = 0.0F;
    float swingDegrees = 0.0F;  // DIR * MAX
    bool latches = false;       // AI_DOOR: rastet beim Schließen hörbar ein (Ton 12 im Programm)
};

// Alle Türen eines Levels mit Modell, in der Reihenfolge ihrer Instanzen: Raumtüren (AI_LOCKEDDOOR)
// und frei bedienbare Schranktüren (AI_DOOR mit senkrechter Achse).
std::vector<DoorCopy> findDoors(const Level& level);

struct DoorPose {
    float angleDegrees = 0.0F;  // um die senkrechte Achse durch das Scharnier
    bool present = true;        // false: Das Gegenstück aus dem anderen Level vertritt diese Tür.
};

// Ergebnis von DoorSet::use.
struct DoorAction {
    std::string_view door;  // Name der Tür vor der Figur, leer: keine
    bool locked = false;

    // true, wenn sich eine Tür in Bewegung gesetzt hat.
    explicit operator bool() const { return !door.empty() && !locked; }
};

// Zustand aller Türen.
//
// Gleichnamige Türen haben einen gemeinsamen Zustand. Beschreiben zwei Level dieselbe Öffnung, ist das
// ein Flügel mit zwei Ansichten; liegen sie nebeneinander (Haustür), sind es zwei Flügel.
// Beim Öffnen bewegt sich, was von der Figur weg schwingt. Gibt es das nicht, schwingt die Tür auf
// die Figur zu und wartet, bis diese aus dem Weg ist.
class DoorSet {
public:
    explicit DoorSet(std::vector<DoorCopy> copies = {});

    // Öffnet oder schließt die nächste Tür vor der Figur. `facing` ist die Blickrichtung.
    DoorAction use(core::Vec3 feet, core::Vec3 facing);

    // Eine gesperrte Tür lässt sich nicht öffnen.
    void setLocked(std::string_view name, bool locked);
    void unlockAll();
    bool isLocked(std::string_view name) const;
    // Bewegt die Türen. Eine Tür wartet, solange ihr die Figur im Weg steht.
    void update(float seconds, core::Vec3 feet, const WalkerSettings& settings);

    // 0 = zu, 1 = ganz offen. Unbekannte Namen gelten als offen.
    float openness(std::string_view name) const;
    // Wie viele Schranktüren seit dem letzten Aufruf ganz zugefallen sind.
    int takeLatches() { return std::exchange(latched_, 0); }
    bool contains(std::string_view name) const;

    std::span<const DoorCopy> copies() const { return copies_; }
    DoorPose pose(std::size_t copy) const;
    // Die derzeit festen Türflächen.
    std::vector<Panel> panels() const;

private:
    struct Group {
        std::string name;
        float openness = 0.0F;
        bool opening = false;
        bool locked = false;
        bool latches = false;
    };
    struct Leaf {
        std::size_t group = 0;
        std::vector<std::size_t> copies;
        std::size_t active = 0;  // gilt, solange die Tür nicht zu ist
        bool moves = true;       // bleibt beim laufenden Öffnen sonst zu
    };

    Panel panel(std::size_t copy, float openness) const;
    float opennessOf(const Leaf& leaf) const { return leaf.moves ? groups_[leaf.group].openness : 0.0F; }
    void chooseViews(std::size_t group, core::Vec3 feet);

    std::vector<DoorCopy> copies_;
    std::vector<std::size_t> leafOf_;  // je Eintrag in copies_
    std::vector<Leaf> leaves_;
    std::vector<Group> groups_;
    int latched_ = 0;
};

}  // namespace garfield::world

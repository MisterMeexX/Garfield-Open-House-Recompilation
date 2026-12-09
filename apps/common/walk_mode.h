#pragma once

#include <cstddef>
#include <vector>

#include "render/fly_camera.h"
#include "render/scene_builder.h"
#include "world/character.h"
#include "world/explorer.h"
#include "world/figure_animator.h"

namespace garfield::platform {

// Eingaben eines Bildes: -1 bis 1 je Achse, bezogen auf die Blickrichtung.
struct WalkInput {
    float forward = 0.0F;
    float right = 0.0F;
    bool run = false;
    bool jump = false;
};

// Führt eine Figur mit Kollision durch die Level und die Kamera an ihr: von hinten oder aus ihren Augen.
class WalkMode {
public:
    // `explorer` und `character` müssen so lange leben wie der Laufmodus. Der Stand von `explorer`
    // beim Erzeugen ist die Grundlage beim Laden.
    WalkMode(world::Explorer& explorer, const world::Character& character)
        : fresh_(explorer), explorer_(explorer), character_(character), animator_(character.durations()) {}

    // Setzt die Figur unter die Kamera. Ist dort in keinem der `levels` Boden, startet sie am
    // Ankunftspunkt eines Übergangs in eines dieser Level, notfalls im Erdgeschoss.
    bool enter(render::FlyCamera& camera, const std::vector<int>& levels);
    void leave() { active_ = false; }
    // Übernimmt eine bereits aufgestellte Figur (neues Spiel, geladener Stand): Kamera dahinter.
    void attach(render::FlyCamera& camera);
    void playUse() { animator_.playDoor(); }  // Griff nach Tür oder Schublade
    // Blickrichtung der Figur, waagerecht und Länge 1.
    core::Vec3 facing(const render::FlyCamera& camera) const { return ahead(camera); }
    void update(render::FlyCamera& camera, const WalkInput& input, float seconds);
    void toggleView(render::FlyCamera& camera);
    bool thirdPerson() const { return thirdPerson_; }

    world::DoorAction useDoor(const render::FlyCamera& camera);
    void unlockAll() { explorer_.unlockAll(); }
    // Festhalten an bzw. Loslassen von einer Stange; false, wenn keine in Reichweite ist.
    bool toggleClimb() { return explorer_.toggleClimb(); }
    bool climbing() const { return explorer_.climbing(); }
    // Zustand der Gegenstände von `level`, in der Reihenfolge von world::findPickups().
    std::vector<bool> gonePickups(int level) const;
    // Wie weit sich die Gegenstände von ihrem Platz entfernt haben (Aufziehfiguren).
    std::vector<core::Vec3> pickupOffsets(int level) const;
    // Welche Plätze von `level` gefüllt sind, in der Reihenfolge von world::findReturnSpots().
    std::vector<bool> filledReturns(int level) const;
    const world::Errands& errands() const { return explorer_.errands(); }
    std::size_t carriedCount() const { return explorer_.carriedCount(); }
    std::vector<std::string> carried() const { return explorer_.carried(); }
    bool useGenerator() { return explorer_.useGenerator(); }
    world::SaveState save() const { return explorer_.save(); }
    // Setzt auf den Spielstand zurück und wechselt in den Laufmodus.
    bool restore(render::FlyCamera& camera, const world::SaveState& state);
    // Schublade vor der Figur auf oder zu.
    bool useDrawer(const render::FlyCamera& camera);
    // Verschiebungen des Beweglichen von `level`, in der Reihenfolge von world::findMovables().
    std::vector<core::Vec3> movableOffsets(int level) const;
    // Verschiebung der Bälle von `level` gegenüber ihrer Ausgangslage, in der Reihenfolge von world::findBalls().
    std::vector<core::Vec3> ballOffsets(int level) const;
    // Drehwinkel der Dekoration von level nach seconds, in der Reihenfolge von world::findDecor().
    std::vector<float> decorAngles(int level, float seconds) const;
    std::size_t pickupCount(world::PickupKind kind) const;
    std::size_t takenCount(world::PickupKind kind) const;
    // Die seit dem letzten Aufruf gefundenen Gegenstände.
    std::vector<world::Pickup> newPickups();
    // Stellung der Türen von `level`, in der Reihenfolge von world::findDoors().
    std::vector<world::DoorPose> doorPoses(int level) const;
    // Die Figur in Weltkoordinaten; leer, wenn sie nicht zu sehen ist.
    render::TriangleList figure() const;

    bool active() const { return active_; }
    int level() const { return explorer_.level(); }
    // Das Level der Figur und alle, in die von dort ein Übergang führt.
    std::vector<int> levelsInSight() const;

private:
    core::Vec3 ahead(const render::FlyCamera& camera) const;
    void placeCamera(render::FlyCamera& camera) const;

    const world::Explorer fresh_;  // Stand zu Spielbeginn, Grundlage beim Laden
    world::Explorer& explorer_;
    const world::Character& character_;
    world::FigureAnimator animator_;
    bool active_ = false;
    bool thirdPerson_ = true;
    float eyeHeight_ = 0.0F;  // geglättete Höhe, der die Kamera folgt
    float facing_ = 0.0F;     // Blickrichtung der Figur in Grad, wie beim Gieren der Kamera
    std::vector<bool> announced_;
};

}  // namespace garfield::platform

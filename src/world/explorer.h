#pragma once

// Begehen mehrerer geladener Level: Die Figur kollidiert immer mit genau einem Level und wechselt
// es an den AI_PORTAL-Objekten (Regeln siehe WORLD_ARCHITECTURE.md).

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/math.h"
#include "world/arlene.h"
#include "world/climbing.h"
#include "world/creatures.h"
#include "world/doors.h"
#include "world/errands.h"
#include "world/locks.h"
#include "world/motion.h"
#include "world/odie.h"
#include "world/balls.h"
#include "world/decor.h"
#include "world/movables.h"
#include "world/pickups.h"
#include "world/race.h"
#include "world/save_state.h"
#include "world/walker.h"
#include "world/world.h"

namespace garfield::world {

// Übergang von einem Level in ein anderes, in Weltkoordinaten.
struct Transition {
    std::string name;
    int from = 0;
    int to = 0;

    // Treppe: Auslösebox, nur in Richtung `direction`. Tür: Linie quer zu `direction`.
    bool isBox = false;
    core::Vec3 center;     // Boxmitte bzw. Punkt auf der Linie
    core::Vec3 half;       // nur Box
    core::Vec3 direction;  // waagerecht, Länge 1

    core::Vec3 arrival;  // PLAY-Punkt im Ziel, falls dort an der Stelle kein Boden ist
    std::string door;    // Name der Tür davor (PORT), sonst leer
};

// Liest die Übergänge zwischen den geladenen Leveln aus deren Portalen und Kontrollpunkten.
std::vector<Transition> findTransitions(const World& world);

// Was beim Ansprechen einer Figur geschieht.
enum class Talk {
    Nobody,         // niemand in Reichweite
    ArleneAsks,     // sie wünscht sich die Blumen der aktuellen Stufe
    ArleneThanks,   // Strauß abgegeben, sie will den nächsten
    ArleneRewards,  // letzter Strauß: die Soße erscheint
    ArleneDone,
    RaceStarts,
    RaceRunning,
    CliveAsks,      // noch laufen Aufziehfiguren herum
    CliveThanks     // alle sind eingefangen
};

class Explorer {
public:
    // `world` wird nur beim Erzeugen gelesen; spätere Root-Transforms bleiben unberücksichtigt.
    explicit Explorer(const World& world);

    // Stellt die Figur auf den höchsten Boden unter `eye`, den eines der Level in `candidates` hat.
    bool placeBelow(core::Vec3 eye, const std::vector<int>& candidates);
    // Stellt die Figur in `level` an `position`; false, wenn dort darunter kein Boden ist.
    bool place(int level, core::Vec3 position);

    void update(core::Vec3 velocity, bool jump, float seconds);
    // Öffnet oder schließt die Tür vor der Figur; `facing` ist die Blickrichtung.
    DoorAction useDoor(core::Vec3 facing) { return doors_.use(walker_.feet, facing); }
    // Zieht die Schublade vor der Figur auf oder zu.
    bool useDrawer(core::Vec3 facing) { return movables_.use(level_, walker_.feet, facing); }
    bool pushing() const { return movables_.pushing(); }
    int takeDoorLatches() { return doors_.takeLatches(); }
    bool lastDrawerOpened() const { return movables_.lastUseOpened(); }
    const MovableSet& movables() const { return movables_; }
    const BallSet& balls() const { return balls_; }
    // Dekoration aller Level (siehe decorAngle).
    const std::vector<DecorCopy>& decor() const { return decor_; }
    // Öffnet oder schließt den Deckel der Truhe vor der Figur; false, wenn keine in Reichweite ist.
    bool useChest(core::Vec3 facing);
    // Drehwinkel der Dekoration von `level` nach `seconds` Spielzeit, in der Reihenfolge von findDecor().
    std::vector<float> decorAngles(int level, float seconds) const;
    // Wie weit der Deckel von findDecor()[index] offen ist (0 bis 1).
    float lidOpenness(std::size_t index) const { return lid_.at(index).open; }
    // Hält sich an der nächsten Stange fest bzw. lässt wieder los; false, wenn keine in Reichweite ist.
    bool toggleClimb();
    bool climbing() const { return post_.has_value(); }
    // Bewegung an der Stange: `up` und `around` von -1 bis 1, `jump` springt ab.
    void climb(float up, float around, bool jump, float seconds);
    const std::vector<ClimbPost>& climbPosts() const { return posts_; }
    // Achse der Stange, an der die Figur hängt.
    std::optional<core::Vec3> postAxis() const;
    // Liegt zwischen den Punkten eine Kollisionsfläche des Levels der Figur oder ein Türblatt?
    bool lineBlocked(core::Vec3 from, core::Vec3 to) const;

    static constexpr std::size_t kMaxCarried = 3;  // PS2-Limit: 3 Inventar-Slots (GRA:hud/invslot)
    static constexpr std::size_t kMaxChest = 20;   // PS2-Truhe: 20 Lagerplätze

    // Deckt versteckte Schlüssel auf (z. B. für die Inspektions-Prüfung).
    void revealKeys();
    // Schließt alle Türen auf und deckt alle Schlüssel auf.
    void unlockAll() {
        doors_.unlockAll();
        revealKeys();
        unlockedAll_ = true;
    }

    SaveState save() const;
    // Auf einen frisch erzeugten Explorer anzuwenden; false, wenn am gespeicherten Ort kein Boden ist.
    bool restore(const SaveState& state);

    // Alle Gegenstände; die Figur nimmt sie im Vorbeigehen mit. Ein Schlüssel schließt dabei seine
    // Tür auf. Dinge ohne Platz (FGnermal) bleiben liegen.
    const std::vector<Pickup>& pickups() const { return pickups_; }
    bool isTaken(std::size_t index) const { return taken_.at(index); }
    bool isHidden(std::size_t index) const { return hidden_.at(index); }  // noch nicht ausgegeben
    // Benutzt einen Spender in Reichweite (Gefrierfach); false, wenn dort nichts mehr kommt.
    bool useGenerator();
    // Staubsauger, einmal je Bild: Solange `held`, wächst die Saugkraft wie im Original (0x35EEC0) um
    // 200 je Sekunde bis 100 und mit ihr die Reichweite bis 2000 vor der Düse. Eingesaugt wird je Bild
    // höchstens das nächste frei sichtbare Ding vor der Figur, Spinnen erst ab einer Kraft über 85.
    // Der Öffnungswinkel ist selbst gewählt. Rückgabe ist die Zahl der eingesaugten Dinge (0 oder 1).
    std::size_t vacuum(core::Vec3 facing, bool held, float seconds);
    float suction() const { return suction_; }  // 0 bis 100
    void stopVacuum() { suction_ = 0.0F; }
    // Spricht Arlene oder Nermal an, wenn die Figur davor steht.
    Talk talk();
    const ArleneQuest& arlene() const { return arlene_; }
    // Das laufende Wettrennen; nach dem Ende liefert takeRaceResult() einmal den Ausgang.
    const std::optional<Race>& race() const { return race_; }
    std::optional<Race::State> takeRaceResult();
    void abortRace() { race_.reset(); }

    // Position eines Gegenstands jetzt: Aufziehfiguren bewegen sich.
    core::Vec3 pickupOffset(std::size_t index) const;
    const std::vector<Spider>& spiders() const { return spiders_; }
    // Die übrigen Figuren (Arlene, Nermal, Odie, Clive) an ihrem Platz.
    const std::vector<Creature>& creatures() const { return creatures_; }
    // Odie in jedem Level, in dem ihn das Programm erzeugt; bewegt sich nur, wenn die Figur dort ist.
    // Odie-Verhalten: true = entschärft (kein Anrempeln).
    void setOdieTamed(bool tamed) { odieTamed_ = tamed; }
    bool odieTamed() const { return odieTamed_; }
    const std::vector<Odie>& odies() const { return odies_; }
    // Tritt nach Odie vor der Figur (Blick `facing`); wahr bei Treffer.
    bool kickOdie(core::Vec3 facing);
    bool kickSpider(core::Vec3 facing);
    // Was Odie seit dem letzten Aufruf getan hat oder dem er geschah.
    std::vector<OdieEvent> takeOdieEvents() { return std::exchange(odieEvents_, {}); }
    // Ist die Figur zu sehen? Nermal erscheint erst, wenn das Päckchen am Briefkasten aufgehoben ist.
    bool present(const Creature& creature) const;
    // Wurde die Figur seit dem letzten Aufruf von einer Spinne erwischt?
    bool takeSpiderHit() { return std::exchange(spiderHit_, false); }
    // Richtet die Antenne auf dem Dach, wenn die Figur davor steht.
    bool fixAerial();
    bool aerialFixed() const { return aerialFixed_; }
    bool raceWon() const { return raceWon_; }
    // Steht die Figur am Puzzletisch (AI_jigpuzzle)?
    bool atPuzzleTable() const;
    std::size_t windupsLeft() const;
    // Trägt die Figur diesen Gegenstand noch bei sich?
    bool carries(std::string_view item) const;
    std::vector<std::string> carried() const;  // in der Reihenfolge der Gegenstände
    std::size_t carriedCount() const { return carried().size(); }
    // Die max. 3 Inventar-Slots (ohne Blumen) sowie Auswahl, Ablegen und Truhen-Lager.
    std::vector<std::string> slotItems() const;
    std::size_t slotCount() const { return slotItems().size(); }
    std::size_t selectedSlot() const { return selectedSlot_; }
    void selectSlot(std::size_t slot);
    void cycleSlot();
    bool dropSelected();
    const std::vector<std::string>& chest() const;
    bool storeInChest(std::size_t slot);
    bool takeFromChest(std::size_t index);
    // Plätze, an die Gegenstände gehören; abgelegt wird im Vorbeigehen.
    const Errands& errands() const { return errands_; }

    const DoorSet& doors() const { return doors_; }
    int level() const { return level_; }
    const Walker& walker() const { return walker_; }
    core::Vec3 eye() const;
    const WalkerSettings& settings() const { return settings_; }
    const std::vector<Transition>& transitions() const { return transitions_; }

private:
    struct Ground {
        int level = 0;
        CollisionWorld collision;
    };

    const CollisionWorld* collisionOf(int level) const;
    enum class Contact {
        None,
        Crossed,  // Übergang durchschritten bzw. Box betreten
        Blocked   // Tür, die im Kollisionsmesh zu ist, und die Figur drückt dagegen
    };

    Contact contact(const Transition& transition, core::Vec3 before, core::Vec3 intended) const;
    void follow(const Transition& transition, Contact contact);
    bool reaches(const Pickup& item) const;
    // Liegt `target` von der Düse `nozzle` aus im Kegel um `facing` und ist frei sichtbar?
    bool inSuction(core::Vec3 target, core::Vec3 nozzle, const std::optional<core::Vec3>& facing) const;
    void collectPickups();
    bool canTake(std::size_t index) const;
    void take(std::size_t index);  // aufheben und ggf. die Tür aufschließen
    void updateRoomKeys();         // schaltet Raum-Schlüssel frei, sobald der Raum sauber ist
    void holdOnPost();
    void reveal(std::string_view reward);  // lässt eine Belohnung erscheinen
    void updateRace(float seconds);
    void updateMotion(float seconds);

    std::vector<Ground> grounds_;
    std::vector<Transition> transitions_;
    DoorSet doors_;
    MovableSet movables_;
    BallSet balls_;
    std::vector<DecorCopy> decor_;
    struct Lid {
        float open = 0.0F;  // 0 bis 1
        bool opening = false;
    };
    std::vector<Lid> lid_;  // je Eintrag in decor_
    std::vector<Pickup> pickups_;
    std::vector<ClimbPost> posts_;
    std::optional<std::size_t> post_;  // die Stange, an der die Figur hängt
    float postAngle_ = 0.0F;           // von welcher Seite, im Bogenmaß
    std::vector<bool> taken_;
    std::vector<bool> hidden_;
    std::vector<std::optional<std::pair<int, core::Vec3>>> dropped_;  // abgelegte Position je Pickup
    std::vector<bool> inChest_;                                       // aktuell in der Truhe gelagert
    std::vector<std::vector<std::string>> chests_;                    // je Truhe (decor_) bis zu 20 Slots
    std::size_t activeChest_ = 0;
    std::size_t selectedSlot_ = 0;
    float dropCooldown_ = 0.0F;
    bool unlockedAll_ = false;
    Errands errands_;
    ArleneQuest arlene_;
    std::vector<Creature> creatures_;
    std::vector<core::Vec3> raceTrack_;
    std::optional<Race> race_;
    std::optional<Race::State> raceResult_;
    std::uint32_t raceSeed_ = 1;
    bool raceWon_ = false;
    std::vector<Spider> spiders_;
    std::vector<Odie> odies_;
    std::vector<OdieEvent> odieEvents_;
    bool odieTamed_ = false;
    std::optional<std::pair<int, core::Vec3>> aerial_;
    std::optional<std::pair<int, core::Vec3>> puzzleTable_;
    bool aerialFixed_ = false;
    bool spiderHit_ = false;
    float suction_ = 0.0F;
    float elapsed_ = 0.0F;       // Spielzeit, treibt die Bewegungen
    float knockSeconds_ = 0.0F;  // solange weicht die Figur zurück
    core::Vec3 knock_;
    WalkerSettings settings_;
    Walker walker_;
    core::Vec3 lastSafe_;  // letzter Standort, falls die Figur aus der Welt fällt
    float lowest_ = 0.0F;
    int level_ = 0;
};

}  // namespace garfield::world

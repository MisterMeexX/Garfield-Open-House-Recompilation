// Lädt alle Level aus den Original-Archiven und gibt eine Übersicht aus.
// Aufruf: garfield_inspect [Datenverzeichnis] [--sweep]   (Standard: extracted/DATA)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <set>
#include <string_view>
#include <tuple>
#include <vector>

#include "core/file.h"
#include "core/text.h"
#include "formats/vag.h"
#include "world/balls.h"
#include "world/character.h"
#include "world/decor.h"
#include "world/doors.h"
#include "world/explorer.h"
#include "world/world.h"

namespace {

using garfield::world::Level;
using garfield::world::MeshKind;

// Prüft, dass jeder Weltvertex über die BSP wieder in seinem eigenen Sektor gefunden wird.
std::size_t countBspMisses(const Level& level, float tolerance) {
    std::size_t misses = 0;
    for (std::size_t sector = 0; sector < level.sectorCount(); ++sector) {
        for (std::size_t i = 0; i < level.sectorTriangleCount(sector); ++i) {
            for (const auto& vertex : level.sectorTriangle(sector, i).vertices) {
                const auto found = level.sectorsAt(vertex, tolerance);
                if (std::ranges::find(found, sector) == found.end()) {
                    ++misses;
                }
            }
        }
    }
    return misses;
}

// Rückgabe: Anzahl der BSP-Fehltreffer, ohne und mit einer beliebigen Root-Transformation.
std::size_t checkBsp(Level& level) {
    std::size_t misses = countBspMisses(level, 0.1F);
    level.setRootTransform(garfield::core::Transform(37.0F, {12000.0F, -300.0F, 4500.0F}));
    misses += countBspMisses(level, 0.1F);
    level.setRootTransform({});

    std::size_t triangles = 0;
    for (std::size_t sector = 0; sector < level.sectorCount(); ++sector) {
        triangles += level.sectorTriangleCount(sector);
    }
    std::printf("             Welt %6zu Dreiecke in %3zu Sektoren, BSP-Fehltreffer %zu\n", triangles,
                level.sectorCount(), misses);
    return misses;
}

// Jedes platzierte Modell einmal auflösen und fehlende Dateien nennen.
void printModels(const Level& level) {
    std::size_t triangles = 0;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        triangles += level.instanceTriangles(i).size();
    }
    std::printf("             Modelle %4zu platziert, %6zu Dreiecke, nicht gefunden %zu", level.instanceCount(),
                triangles, level.missingModels().size());
    for (const auto& name : level.missingModels()) {
        std::printf(" %s", name.c_str());
    }
    std::printf("\n");
}

// Nennt Texturnamen, die ein Material verlangt, aber keine Datei des Levels mitbringt.
void printTextures(const Level& level) {
    std::set<std::string_view> unbound;
    const auto check = [&unbound](const garfield::world::GeometryTriangle& triangle) {
        if (!triangle.texture.empty() && triangle.textureIndex == garfield::world::kNoTexture) {
            unbound.insert(triangle.texture);
        }
    };
    for (std::size_t sector = 0; sector < level.sectorCount(); ++sector) {
        for (std::size_t i = 0; i < level.sectorTriangleCount(sector); ++i) {
            check(level.sectorTriangle(sector, i));
        }
    }
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        for (const auto& triangle : level.instanceTriangles(i)) {
            check(triangle);
        }
    }
    std::printf("             Texturen %4zu geladen, nicht gefunden %zu", level.textureCount(), unbound.size());
    for (const auto name : unbound) {
        std::printf(" %.*s", static_cast<int>(name.size()), name.data());
    }
    std::printf("\n");
}

void printLevel(const Level& level) {
    const auto& descriptor = level.descriptor();
    float low = 0.0F;
    float high = 0.0F;
    for (std::size_t i = 0; i < level.vertexCount(MeshKind::Collision); ++i) {
        const float y = level.vertex(MeshKind::Collision, i).y;
        low = i == 0 ? y : std::min(low, y);
        high = i == 0 ? y : std::max(high, y);
    }
    // Jedes Objekt einmal auflösen, damit ungültige Werte sofort auffallen.
    for (std::size_t i = 0; i < level.objectCount(); ++i) {
        (void)level.placement(i);
    }
    std::printf("%2d %-9.*s Kollision %5zu Dreiecke, Kamera %4zu, Objekte %4zu, Y %7.0f .. %6.0f\n",
                descriptor.id, static_cast<int>(descriptor.name.size()), descriptor.name.data(),
                level.triangleCount(MeshKind::Collision), level.triangleCount(MeshKind::Camera),
                level.objectCount(), low, high);
}

// Läuft in Schritten auf `target` zu, bis es erreicht ist oder `stopAtLevel` betreten wird.
void walkTowards(garfield::world::Explorer& explorer, garfield::core::Vec3 target, int stopAtLevel = -1) {
    constexpr float kSpeed = 3000.0F;
    constexpr float kStep = 1.0F / 60.0F;
    for (int i = 0; i < 600 && explorer.level() != stopAtLevel; ++i) {
        const auto offset = target - explorer.walker().feet;
        const float distance = std::hypot(offset.x, offset.z);
        if (distance < 100.0F) {
            break;
        }
        explorer.update(offset * (kSpeed / distance), false, kStep);
    }
}

// Geht bis an die Tür des Übergangs, öffnet sie und wartet, bis sie offen ist.
void openDoor(garfield::world::Explorer& explorer, const garfield::world::Transition& transition) {
    if (transition.door.empty()) {
        return;
    }
    walkTowards(explorer, transition.center, transition.to);
    explorer.useDoor(transition.center - explorer.walker().feet);
    for (int i = 0; i < 60; ++i) {
        explorer.update({}, false, 1.0F / 60.0F);
    }
}

// Probelauf durch jeden Übergang: vom eigenen PLAY-Punkt hindurch bis zum PLAY-Punkt drüben.
std::size_t checkTransitions(const garfield::world::World& world) {
    std::size_t failed = 0;
    std::printf("\nProbelauf durch die Übergänge:\n");
    const auto transitions = garfield::world::findTransitions(world);
    for (const auto& transition : transitions) {
        garfield::world::Explorer explorer(world);  // frisch, damit alle Türen zu sind
        explorer.unlockAll();  // Schlüssel prüft checkKeys
        const auto& all = transitions;
        const auto back = std::ranges::find_if(all, [&transition](const auto& other) {
            return other.name == transition.name && other.from == transition.to;
        });
        bool arrived = false;
        if (back != all.end() &&
            explorer.place(transition.from, back->arrival + garfield::core::Vec3{0.0F, 800.0F, 0.0F})) {
            openDoor(explorer, transition);
            if (transition.isBox) {
                walkTowards(explorer, transition.center, transition.to);
            }
            walkTowards(explorer, transition.center + transition.direction * 900.0F, transition.to);
            if (explorer.level() == transition.to) {
                walkTowards(explorer, transition.arrival);
                const auto offset = transition.arrival - explorer.walker().feet;
                // Verglichen wird mit dem Boden unter dem PLAY-Punkt: Dieser schwebt teils weit darüber.
                garfield::world::Explorer reference(world);
                arrived = explorer.level() == transition.to && std::hypot(offset.x, offset.z) < 600.0F &&
                          reference.place(transition.to, transition.arrival + garfield::core::Vec3{0.0F, 800.0F, 0.0F}) &&
                          std::abs(reference.walker().feet.y - explorer.walker().feet.y) < 500.0F;
            }
        }
        const auto& feet = explorer.walker().feet;
        std::printf("  %-12s %2d -> %2d  %-10s %s", transition.name.c_str(), transition.from, transition.to,
                    transition.door.c_str(), arrived ? "ok" : "NICHT erreicht");
        std::printf("   (Ende in Level %2d bei %6.0f %6.0f %6.0f)\n", explorer.level(), feet.x, feet.y, feet.z);
        failed += arrived ? 0 : 1;
    }
    return failed;
}

using garfield::world::PickupKind;

// Geht von jedem Schlüssel-PLAY-Punkt zum Schlüssel; er muss dabei aufgehoben werden.
std::size_t checkKeys(const garfield::world::World& world) {
    std::size_t failed = 0;
    std::printf("\nSchlüssel:\n");
    const std::size_t count = garfield::world::Explorer(world).pickups().size();
    for (std::size_t i = 0; i < count; ++i) {
        garfield::world::Explorer explorer(world);
        explorer.revealKeys();
        const auto& key = explorer.pickups()[i];
        if (key.kind != PickupKind::Key) {
            continue;
        }
        bool found = false;
        if (key.play && explorer.place(key.level, *key.play + garfield::core::Vec3{0.0F, 800.0F, 0.0F})) {
            walkTowards(explorer, key.position);
            found = explorer.isTaken(i);
        }
        std::string_view room = "nichts";
        for (const auto& lock : garfield::world::locks()) {
            if (lock.key == key.name) {
                room = lock.room;
            }
        }
        std::printf("  %-8s in Level %2d  %s  (öffnet %.*s)\n", key.name.c_str(), key.level,
                    found ? "erreichbar" : "NICHT erreicht", static_cast<int>(room.size()), room.data());
        failed += found ? 0 : 1;
    }
    return failed;
}

// Ziele, die der Probelauf noch nicht hat: liegende Gegenstände und leere Plätze.
std::vector<std::pair<int, garfield::core::Vec3>> openTargets(const garfield::world::Explorer& explorer) {
    std::vector<std::pair<int, garfield::core::Vec3>> targets;
    for (std::size_t i = 0; i < explorer.pickups().size(); ++i) {
        if (!explorer.isTaken(i)) {
            targets.emplace_back(explorer.pickups()[i].level, explorer.pickups()[i].position);
        }
    }
    const auto& errands = explorer.errands();
    for (std::size_t i = 0; i < errands.spots().size(); ++i) {
        if (!errands.isFilled(i) && explorer.carries(errands.spots()[i].item)) {
            targets.emplace_back(errands.spots()[i].level, errands.spots()[i].position);
        }
    }
    return targets;
}

// Läuft von einem Standort aus alles ab, was erreichbar ist: öffnet Türen im Weg, nimmt Gegenstände
// mit. Gesprungen wird erst, wenn zu Fuß nichts Neues mehr bleibt, und nur an Hindernissen und
// Kanten. So verdrängen Landepunkte keine Standorte, die zu Fuß erreichbar sind.
// eached sammelt alle Standorte, auf denen die Figur gestanden hat (Level, Füße).
void explore(garfield::world::Explorer& explorer, bool& metNermal,
             std::vector<std::pair<int, garfield::core::Vec3>>& reached) {
    using garfield::core::Vec3;
    constexpr float kStep = 1.0F / 60.0F;
    constexpr float kCell = 300.0F;
    constexpr float kLedge = 200.0F;
    constexpr float kStepBack = 900.0F;
    const Vec3 lift{0.0F, 100.0F, 0.0F};
    struct Spot {
        int level;
        Vec3 feet;
    };
    struct Leap {
        Spot from;
        Vec3 direction;
    };
    std::set<std::tuple<int, int, int, int>> seen;
    std::vector<Spot> pending{{explorer.level(), explorer.walker().feet}};
    std::vector<Leap> leaps;
    std::vector<Spot> visited;
    std::size_t aimed = 0;  // so viele Standorte haben schon Anlaufsprünge versucht
    const auto remember = [&] {
        const Vec3 feet = explorer.walker().feet;
        const auto cell = [](float value) { return static_cast<int>(std::lround(value / kCell)); };
        if (seen.emplace(explorer.level(), cell(feet.x), cell(feet.y), cell(feet.z)).second) {
            explorer.useGenerator();
            reached.emplace_back(explorer.level(), feet);
            // Arlene nimmt ihre Blumen an, sobald die Figur mit dem Strauß vor ihr steht.
            if (explorer.talk() == garfield::world::Talk::RaceStarts) {
                metNermal = true;
                explorer.abortRace();  // das Rennen wird eigens geprüft
            }
            pending.push_back({explorer.level(), feet});
        }
    };
    const auto walkFrom = [&](const Spot& spot, Vec3 direction) {
        bool blocked = false;
        // Zweiter Versuch, falls eine Tür im Weg war.
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!explorer.place(spot.level, spot.feet + lift)) {
                return;
            }
            for (int i = 0; i < 6; ++i) {
                explorer.update(direction * 3000.0F, false, kStep);
            }
            const Vec3 moved = explorer.walker().feet - spot.feet;
            blocked = explorer.level() == spot.level && std::hypot(moved.x, moved.z) <= kCell * 0.5F;
            if (!blocked) {
                break;
            }
            const auto action = explorer.useDoor(direction);
            if (!action || explorer.doors().openness(action.door) >= 1.0F) {
                break;
            }
            const auto wait = [&] {
                for (int i = 0; i < 40; ++i) {
                    explorer.update({}, false, kStep);
                }
            };
            wait();
            // Schwingt die Tür auf die Figur zu, muss diese erst zurücktreten.
            if (explorer.doors().openness(action.door) < 1.0F &&
                explorer.place(spot.level, spot.feet - direction * kStepBack + lift)) {
                wait();
            }
        }
        remember();
        if (blocked || explorer.walker().feet.y < spot.feet.y - kLedge) {
            leaps.push_back({spot, direction});
        }
    };
    const auto leap = [&](const Leap& jump) {
        for (const float speed : {1000.0F, 3000.0F}) {
            if (!explorer.place(jump.from.level, jump.from.feet + lift)) {
                return;
            }
            for (int i = 0; i < 90 && (i < 2 || !explorer.walker().grounded); ++i) {
                explorer.update(jump.direction * speed, i == 0, kStep);
            }
            if (explorer.walker().grounded) {
                remember();
            }
        }
    };
    // Stangen: Ist ihr Fuß erreicht, wird aus mehreren Höhen in alle Richtungen abgesprungen.
    std::vector<bool> climbed(explorer.climbPosts().size());
    const auto climbFrom = [&](const Spot& spot) {
        for (std::size_t p = 0; p < climbed.size(); ++p) {
            const auto& post = explorer.climbPosts()[p];
            if (climbed[p] || post.level != spot.level ||
                std::hypot(spot.feet.x - post.axis.x, spot.feet.z - post.axis.z) > 500.0F ||
                spot.feet.y < post.bottom - 200.0F || spot.feet.y > post.bottom + 600.0F) {
                continue;
            }
            climbed[p] = true;
            for (int level = 1; level <= 4; ++level) {
                const float height = post.bottom + (post.top - post.bottom) * static_cast<float>(level) * 0.25F;
                for (int turn = 0; turn < 8; ++turn) {
                    if (!explorer.place(spot.level, spot.feet + lift) || !explorer.toggleClimb()) {
                        return;
                    }
                    for (int k = 0; k < 600 && explorer.walker().feet.y < height - 1.0F; ++k) {
                        explorer.climb(1.0F, 0.0F, false, kStep);
                    }
                    explorer.climb(0.0F, 0.0F, true, kStep);
                    const float angle = static_cast<float>(turn) * 0.7853982F;
                    const Vec3 away{std::cos(angle) * 2000.0F, 0.0F, std::sin(angle) * 2000.0F};
                    for (int k = 0; k < 240 && (k < 2 || !explorer.walker().grounded); ++k) {
                        explorer.update(away, false, kStep);
                    }
                    if (explorer.walker().grounded) {
                        remember();
                    }
                }
            }
        }
    };
    // Zuletzt Anlaufsprünge auf alles zu, was noch fehlt, auch im Rennen. Je grobem Standort einmal.
    std::set<std::tuple<int, int, int, int>> tried;
    const auto aim = [&](const Spot& spot) {
        constexpr float kCoarse = 600.0F;
        const auto cell = [](float value) { return static_cast<int>(std::lround(value / kCoarse)); };
        if (!tried.emplace(spot.level, cell(spot.feet.x), cell(spot.feet.y), cell(spot.feet.z)).second) {
            return;
        }
        // Erst der Staubsauger, dann Anlaufsprünge.
        for (const auto& [level, target] : openTargets(explorer)) {
            const Vec3 offset = target - spot.feet;
            if (level == spot.level && std::hypot(offset.x, offset.z) <= 2400.0F && std::abs(offset.y) <= 3000.0F &&
                explorer.place(spot.level, spot.feet + lift)) {
                // Eine Sekunde saugen und wieder abschalten.
                for (int i = 0; i < 20; ++i) {
                    explorer.vacuum(offset, true, 0.05F);
                }
                explorer.vacuum(offset, false, 1.0F);
            }
        }
        for (const auto& [level, target] : openTargets(explorer)) {
            const Vec3 offset = target - spot.feet;
            if (level != spot.level || std::hypot(offset.x, offset.z) > 4000.0F || std::abs(offset.y) > 2500.0F) {
                continue;
            }
            const float towards = std::atan2(offset.z, offset.x);
            for (const float turn : {-0.25F, 0.0F, 0.25F}) {
                const Vec3 direction{std::cos(towards + turn), 0.0F, std::sin(towards + turn)};
                for (const float speed : {1500.0F, 3000.0F, 6000.0F}) {
                    if (!explorer.place(spot.level, spot.feet + lift)) {
                        return;
                    }
                    for (int i = 0; i < 90 && (i < 2 || !explorer.walker().grounded); ++i) {
                        explorer.update(direction * speed, i == 0, kStep);
                    }
                    if (explorer.walker().grounded) {
                        remember();
                    }
                }
            }
        }
    };
    while (!pending.empty() || !leaps.empty() || aimed < visited.size()) {
        if (pending.empty() && leaps.empty()) {
            aim(visited[aimed++]);
            continue;
        }
        if (pending.empty()) {
            const Leap next = leaps.back();
            leaps.pop_back();
            leap(next);
            continue;
        }
        const Spot spot = pending.back();
        pending.pop_back();
        visited.push_back(spot);
        climbFrom(spot);
        for (const Vec3 direction : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
            walkFrom(spot, direction);
        }
    }
}

// Gewinnt das Rennen mit der echten Laufphysik: die Figur rennt vom Start entlang der Strecke.
bool winRace(const garfield::world::World& world, garfield::world::Explorer& explorer) {
    using garfield::core::Vec3;
    constexpr float kStep = 1.0F / 60.0F;
    std::vector<Vec3> track;
    for (const auto& level : world.levels()) {
        if (auto found = level->raceTrack(); !found.empty()) {
            track = std::move(found);
        }
    }
    // Nermal erscheint erst, wenn das Päckchen am Briefkasten aufgehoben ist.
    for (const auto& item : explorer.pickups()) {
        if (item.kind == PickupKind::Parcel && explorer.place(item.level, item.position + Vec3{0.0F, 800.0F, 0.0F})) {
            explorer.update({}, false, kStep);
        }
    }
    for (const auto& level : world.levels()) {
        for (const auto& creature : garfield::world::findCreatures(*level)) {
            if (creature.kind == garfield::world::CreatureKind::Nermal) {
                explorer.place(creature.level, creature.position + Vec3{0.0F, 800.0F, 0.0F});
            }
        }
    }
    if (track.empty() || explorer.talk() != garfield::world::Talk::RaceStarts) {
        std::printf("  Rennen: kein Start möglich\n");
        return false;
    }
    float along = 0.0F;
    float seconds = 0.0F;
    Vec3 last = explorer.walker().feet;
    int stuck = 0;
    for (int frame = 0; frame < 60 * 600 && explorer.race(); ++frame, seconds += kStep) {
        Vec3 target = garfield::world::splinePoint(track, along);
        Vec3 offset = target - explorer.walker().feet;
        while (std::hypot(offset.x, offset.z) < 900.0F) {
            along += 0.002F;
            target = garfield::world::splinePoint(track, along);
            offset = target - explorer.walker().feet;
        }
        const float length = std::hypot(offset.x, offset.z);
        const bool running = explorer.race()->state() == garfield::world::Race::State::Running;
        const Vec3 velocity = running ? Vec3{offset.x / length * 6000.0F, 0.0F, offset.z / length * 6000.0F} : Vec3{};
        // Hängt die Figur, springt sie, und hilft das nicht, weicht sie kurz zur Seite aus.
        const Vec3 moved = explorer.walker().feet - last;
        last = explorer.walker().feet;
        stuck = running && std::hypot(moved.x, moved.z) < 30.0F ? stuck + 1 : std::max(0, stuck - 1);
        const Vec3 aside{-velocity.z, 0.0F, velocity.x};
        explorer.update(stuck > 40 ? aside : velocity, stuck > 5 && explorer.walker().grounded, kStep);
    }
    const bool won = explorer.takeRaceResult() == garfield::world::Race::State::Won;
    std::printf("  Rennen gegen Nermal und Odie: %s nach %.0f s\n", won ? "gewonnen" : "NICHT gewonnen",
                static_cast<double>(seconds));
    explorer.abortRace();
    return won;
}

// Der nächste Standort der Figur im selben Level, als Text für die Auswertung.
std::string nearest(const std::vector<std::pair<int, garfield::core::Vec3>>& reached, int level,
                    garfield::core::Vec3 target) {
    float best = -1.0F;
    garfield::core::Vec3 at;
    for (const auto& [where, feet] : reached) {
        const float distance = std::hypot(feet.x - target.x, feet.z - target.z);
        if (where == level && (best < 0.0F || distance < best)) {
            best = distance;
            at = feet;
        }
    }
    char text[160];
    std::snprintf(text, sizeof(text), best < 0.0F ? "keiner" : "%.0f entfernt bei %.0f %.0f %.0f", static_cast<double>(best),
                  static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z));
    return text;
}

// Beginnt im Erdgeschoss mit allen Schlössern zu und sucht, bis ein Durchgang nichts mehr einbringt.
// Alle Schlüssel, Puzzleteile und Aufgaben müssen sich so erledigen lassen.
std::size_t checkProgress(const garfield::world::World& world) {
    garfield::world::Explorer explorer(world);
    const auto start = std::ranges::find(explorer.transitions(), 3, &garfield::world::Transition::to);
    if (start == explorer.transitions().end()) {
        return 1;
    }
    const auto origin = start->arrival + garfield::core::Vec3{0.0F, 800.0F, 0.0F};
    const auto& items = explorer.pickups();
    std::vector<bool> reported(items.size());
    std::printf("\nDurchspielen mit verschlossenen Türen:\n");
    std::size_t found = 0;
    std::size_t progress = 0;
    bool metNermal = false;
    std::vector<std::pair<int, garfield::core::Vec3>> reached;
    const bool raceWon = winRace(world, explorer);
    for (int round = 1; explorer.place(3, origin); ++round) {
        explore(explorer, metNermal, reached);
        std::size_t total = 0;
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (items[i].kind == PickupKind::Key && explorer.isTaken(i)) {
                ++total;
                if (!reported[i]) {
                    reported[i] = true;
                    std::printf("  Durchgang %d: %s\n", round, items[i].name.c_str());
                }
            }
        }
        found = total;
        std::size_t now = explorer.errands().done();
        for (std::size_t i = 0; i < items.size(); ++i) {
            now += explorer.isTaken(i) ? 1 : 0;
        }
        std::printf("  Durchgang %d: %zu Aufgaben erledigt\n", round, explorer.errands().done());
        if (now == progress) {
            break;
        }
        progress = now;
    }
    const auto keys = static_cast<std::size_t>(std::ranges::count(items, PickupKind::Key, &garfield::world::Pickup::kind));
    std::printf("  %zu von %zu Schlüsseln gefunden\n", found, keys);
    std::size_t flowers = 0;
    std::size_t picked = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        flowers += items[i].kind == PickupKind::Flower ? 1 : 0;
        picked += items[i].kind == PickupKind::Flower && explorer.isTaken(i) ? 1 : 0;
        if (items[i].kind == PickupKind::Flower && !explorer.isTaken(i)) {
            std::printf("    Blume %s nicht erreicht (Level %d bei %.0f %.0f %.0f)\n", items[i].name.c_str(),
                        items[i].level, items[i].position.x, items[i].position.y, items[i].position.z);
        }
    }
    std::printf("  %zu von %zu Blumen gepflückt, Arlene hat %d von %d Sträußen; Nermal zu Fuß erreicht: %s\n", picked,
                flowers, explorer.arlene().stage(), garfield::world::ArleneQuest::kStages, metNermal ? "ja" : "nein");

    std::size_t pieces = 0;
    const auto jigsaw = static_cast<std::size_t>(
        std::ranges::count(items, PickupKind::JigsawPiece, &garfield::world::Pickup::kind));
    for (std::size_t i = 0; i < items.size(); ++i) {
        pieces += items[i].kind == PickupKind::JigsawPiece && explorer.isTaken(i) ? 1 : 0;
    }
    std::printf("  %zu von %zu Puzzleteilen erreicht; es folgen die fehlenden mit Höhe über dem Boden:\n", pieces,
                jigsaw);
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& item = items[i];
        if (item.kind != PickupKind::JigsawPiece || explorer.isTaken(i)) {
            continue;
        }
        garfield::world::Explorer probe(world);
        const bool floor = probe.place(item.level, item.position);
        std::printf("      nächster Standort: %s\n", nearest(reached, item.level, item.position).c_str());
        std::printf("    %-6s Level %2d  bei %7.0f %6.0f %7.0f  %6.0f\n", item.name.c_str(), item.level,
                    item.position.x, item.position.y, item.position.z,
                    floor ? item.position.y - probe.walker().feet.y : -1.0F);
    }

    // Aufgaben: liegen gebliebene Gegenstände und leere Plätze, je Gegenstand einmal.
    const auto& errands = explorer.errands();
    std::printf("  %zu von %zu Aufgaben erledigt\n", errands.done(), errands.total());
    std::set<std::string> open;
    std::size_t unexplained = 0;
    for (std::size_t i = 0; i < errands.spots().size(); ++i) {
        const auto& spot = errands.spots()[i];
        if (errands.isFilled(i) || !open.insert(spot.item).second) {
            continue;
        }
        const auto source = std::ranges::find_if(items, [&spot](const garfield::world::Pickup& item) {
            return item.kind == PickupKind::Item && garfield::core::equalsIgnoreCase(item.name, spot.item);
        });
        if (source == items.end()) {
            std::printf("    %-14s liegt nirgends aus\n", spot.item.c_str());
            continue;
        }
        ++unexplained;
        const bool taken = explorer.isTaken(static_cast<std::size_t>(source - items.begin()));
        const auto& at = taken ? spot.position : source->position;
        garfield::world::Explorer probe(world);
        const bool floor = probe.place(taken ? spot.level : source->level, at);
        std::printf("      nächster Standort: %s\n", nearest(reached, taken ? spot.level : source->level, at).c_str());
        std::printf("    %-14s %s in Level %2d bei %7.0f %6.0f %7.0f, Höhe %5.0f\n", spot.item.c_str(),
                    taken ? "Platz offen    " : "nicht erreicht ", taken ? spot.level : source->level, at.x, at.y, at.z,
                    floor ? at.y - probe.walker().feet.y : -1.0F);
    }
    return (keys - found) + (jigsaw - pieces) + unexplained + (raceWon && metNermal ? 0 : 1) +
           (explorer.arlene().done() ? 0 : 1);
}

// Dekodiert jede Tondatei. Falsch gelesenes ADPCM übersteuert auf großer Strecke.
std::size_t checkSounds(const std::filesystem::path& audio) {
    std::size_t files = 0;
    std::size_t bad = 0;
    double seconds = 0.0;
    double worst = 0.0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(audio)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".VAG") {
            continue;
        }
        const auto sound = garfield::formats::decodeVag(garfield::core::readFile(entry.path()));
        const auto clipped = std::ranges::count_if(sound.samples, [](std::int16_t s) { return s == 32767 || s == -32768; });
        const double share = sound.samples.empty() ? 1.0
                                                   : static_cast<double>(clipped) / static_cast<double>(sound.samples.size());
        ++files;
        bad += share > 0.02 ? 1 : 0;
        worst = std::max(worst, share);
        seconds += static_cast<double>(sound.samples.size()) / sound.sampleRate;
    }
    std::printf("\nTon: %zu Dateien, %.0f s, stärkste Übersteuerung %.3f %%, auffällig %zu\n", files, seconds,
                worst * 100.0, bad);
    return files == 0 ? 1 : bad;
}

// Lädt die Figur und stellt jede Bewegung einmal dar.
std::size_t checkCharacter(const std::filesystem::path& data) {
    const auto ground = garfield::formats::PakArchive::open(data / "GROUND.PAK");
    const auto character = garfield::world::Character::load(ground);
    std::size_t bad = 0;
    std::printf("\nFigur:\n");
    for (std::size_t i = 0; i < garfield::world::kClipCount; ++i) {
        const auto clip = static_cast<garfield::world::Clip>(i);
        float low = 1.0e9F;
        float high = -1.0e9F;
        for (const auto& triangle : character->pose(clip, character->duration(clip) * 0.5F)) {
            for (const auto& vertex : triangle.vertices) {
                low = std::min(low, vertex.y);
                high = std::max(high, vertex.y);
            }
        }
        const auto file = garfield::world::clipFile(clip);
        std::printf("  %-24.*s %4.2f s, Höhe %5.0f .. %5.0f\n", static_cast<int>(file.size()), file.data(),
                    character->duration(clip), low, high);
        bad += high - low < 300.0F || high - low > 2500.0F ? 1 : 0;
    }
    const std::array<std::pair<const char*, const char*>, 7> castFiles{{
        {"GROUND.PAK", "ode/idle_1.rws"},
        {"GROUND.PAK", "ode/walk.rws"},
        {"GARDEN.PAK", "ode/run.rws"},
        {"GROUND.PAK", "ode/okick.rws"},
        {"ATTIC.PAK", "spider/spididle.rws"},
        {"FIRST.PAK", "arlene/idle1.rws"},
        {"GARDEN.PAK", "nermal/idle.rws"},
    }};
    for (const auto& [pakName, fileName] : castFiles) {
        const auto pak = garfield::formats::PakArchive::open(data / pakName);
        const std::array<std::string_view, 1> files{fileName};
        const auto castChar = garfield::world::Character::load(pak, files);
        float low = 1.0e9F;
        float high = -1.0e9F;
        float minX = 1.0e9F, maxX = -1.0e9F, minZ = 1.0e9F, maxZ = -1.0e9F;
        for (const auto& tri : castChar->pose(std::size_t{0}, 0.0F)) {
            for (const auto& v : tri.vertices) {
                low = std::min(low, v.y);
                high = std::max(high, v.y);
                minX = std::min(minX, v.x);
                maxX = std::max(maxX, v.x);
                minZ = std::min(minZ, v.z);
                maxZ = std::max(maxZ, v.z);
            }
        }
        std::printf("  %-24s %4.2f s, X %5.0f..%5.0f  Y %5.0f..%5.0f  Z %5.0f..%5.0f\n", fileName,
                    castChar->duration(std::size_t{0}), minX, maxX, low, high, minZ, maxZ);
    }
    return bad;
}

}  // namespace

// Dekoration, Bälle und Öffner mit den echten Daten: Der Truhendeckel muss sich beim Öffnen heben, ein Ball
// liegt auf dem Boden.
std::size_t checkProps(const garfield::world::World& world) {
    using garfield::core::Vec3;
    std::printf("\nDekoration, Bälle, Öffner:\n");
    std::size_t bad = 0;
    for (const auto& level : world.levels()) {
        std::size_t hands = 0;
        std::size_t sway = 0;
        for (const auto& piece : garfield::world::findDecor(*level)) {
            if (piece.kind == garfield::world::DecorKind::ChestLid) {
                Vec3 sum{};
                std::size_t count = 0;
                for (const auto& triangle : level->instanceTriangles(piece.instance)) {
                    for (const auto& v : triangle.vertices) {
                        sum = sum + v;
                        ++count;
                    }
                }
                const Vec3 arm = sum * (1.0F / static_cast<float>(std::max<std::size_t>(count, 1))) - piece.pivot;
                const float radians = piece.openDegrees * 3.14159265F / 180.0F;
                const Vec3 turned = arm * std::cos(radians) + garfield::core::cross(piece.axis, arm) * std::sin(radians) +
                                    piece.axis * (garfield::core::dot(piece.axis, arm) * (1.0F - std::cos(radians)));
                const bool rises = turned.y > arm.y;
                std::printf("  Level %2d Truhe %-10s Scharnier (%7.0f %7.0f %7.0f) Achse (%5.2f %5.2f %5.2f) %6.1f Grad, Deckel hebt sich: %s\n",
                            level->descriptor().id, piece.name.c_str(), piece.pivot.x, piece.pivot.y, piece.pivot.z,
                            piece.axis.x, piece.axis.y, piece.axis.z, piece.openDegrees, rises ? "ja" : "NEIN");
                bad += rises ? 0 : 1;
            } else if (piece.kind == garfield::world::DecorKind::Sway) {
                ++sway;
            } else {
                ++hands;
            }
        }
        for (const auto& ball : garfield::world::findBalls(*level)) {
            std::printf("  Level %2d Ball %-8s Mitte (%7.0f %7.0f %7.0f) Radius %.0f Masse %.0f\n", level->descriptor().id,
                        ball.name.c_str(), ball.center.x, ball.center.y, ball.center.z, ball.radius, ball.mass);
        }
        const auto doors = garfield::world::findDoors(*level);
        std::printf("  Level %2d: %zu Uhrzeiger, %zu schwankende Dinge, %zu Türen\n", level->descriptor().id, hands, sway,
                    doors.size());
        for (const auto& d : doors) {
            const float len = std::hypot(d.tip.x - d.hinge.x, d.tip.z - d.hinge.z);
            std::printf("    Tür %-12s hinge(%6.0f,%6.0f,%6.0f) len=%5.0f y=%5.0f..%5.0f swing=%5.1f\n",
                        std::string(d.name).c_str(), d.hinge.x, d.hinge.y, d.hinge.z, len, d.bottom, d.top,
                        d.swingDegrees);
        }
    }
    return bad;
}

// Prüft die Welt-Bounding-Boxen platzierter Möbel/Props: keine entarteten Boxen, keine schwebenden
// Bodenmöbel (AI_PUSH, AI_CHAIR, AI_CHEST) und Deckung mit den Kollisionsquadern (keine unsichtbaren Blocker).
std::size_t checkPropBounds(const garfield::world::World& world) {
    using garfield::core::Vec3;
    std::printf("\nProp-Bounding-Boxen:\n");
    std::size_t bad = 0;
    std::size_t checkedInstances = 0;
    std::size_t checkedMovables = 0;
    garfield::world::Explorer explorer(world);

    for (const auto& level : world.levels()) {
        const int id = level->descriptor().id;
        const auto collision = garfield::world::CollisionWorld::fromLevel(*level);
        const auto& boxes = explorer.movables().boxes(id);

        for (std::size_t i = 0; i < level->instanceCount(); ++i) {
            const auto inst = level->instance(i);
            const auto placement = level->placement(inst.object);
            const auto triangles = level->instanceTriangles(i);
            if (triangles.empty()) {
                continue;
            }
            ++checkedInstances;
            Vec3 bMin{1.0e9F, 1.0e9F, 1.0e9F};
            Vec3 bMax{-1.0e9F, -1.0e9F, -1.0e9F};
            for (const auto& tri : triangles) {
                for (const auto& v : tri.vertices) {
                    bMin.x = std::min(bMin.x, v.x);
                    bMin.y = std::min(bMin.y, v.y);
                    bMin.z = std::min(bMin.z, v.z);
                    bMax.x = std::max(bMax.x, v.x);
                    bMax.y = std::max(bMax.y, v.y);
                    bMax.z = std::max(bMax.z, v.z);
                }
            }
            const Vec3 size = bMax - bMin;
            const int nonZeroAxes = (size.x > 0.0F ? 1 : 0) + (size.y > 0.0F ? 1 : 0) + (size.z > 0.0F ? 1 : 0);
            if (!std::isfinite(size.x) || !std::isfinite(size.y) || !std::isfinite(size.z) ||
                size.x < 0.0F || size.y < 0.0F || size.z < 0.0F || nonZeroAxes < 2) {
                std::printf("  Level %2d %s (%s): entartete Bounding-Box\n", id,
                            std::string(placement.type).c_str(), std::string(placement.name).c_str());
                ++bad;
                continue;
            }

            const Vec3 center = (bMin + bMax) * 0.5F;
            const bool isFloorFurniture = placement.type == "AI_PUSH" || placement.type == "AI_CHAIR" ||
                                          (placement.type == "AI_CHEST" && inst.file.find("chbase") != std::string_view::npos);
            if (isFloorFurniture) {
                const auto floor = collision.floorBelow({center.x, bMax.y + 200.0F, center.z}, 1.0e5F);
                const float gap = floor ? (bMin.y - *floor) : 1.0e5F;
                if (!floor || std::abs(gap) > 150.0F) {
                    std::printf("  Level %2d %s (%s): Bodenabstand %.0f (schwebend/versunken)\n", id,
                                std::string(placement.type).c_str(), std::string(placement.name).c_str(), gap);
                    ++bad;
                }
            }

            if (placement.type == "AI_PUSH" || placement.type == "AI_CHAIR" || placement.type == "AI_DRAWER") {
                const Vec3 half = size * 0.5F;
                const bool matched = std::ranges::any_of(boxes, [&](const garfield::world::Box& box) {
                    return std::abs(box.center.x - center.x) < 25.0F &&
                           std::abs(box.center.y - center.y) < 25.0F &&
                           std::abs(box.center.z - center.z) < 25.0F &&
                           std::abs(box.halfExtent.x - half.x) < 25.0F &&
                           std::abs(box.halfExtent.y - half.y) < 25.0F &&
                           std::abs(box.halfExtent.z - half.z) < 25.0F;
                });
                ++checkedMovables;
                if (!matched) {
                    std::printf("  Level %2d %s (%s): Kollisionsquader weicht von Modell-AABB ab\n", id,
                                std::string(placement.type).c_str(), std::string(placement.name).c_str());
                    ++bad;
                }
            }
        }
    }
    std::printf("  %zu Modellinstanzen geprüft, %zu bewegliche Quader deckungsgleich, Fehler: %zu\n",
                checkedInstances, checkedMovables, bad);
    return bad;
}

// Rasterprobe: Die Figur wird über jedes Level verteilt abgesetzt und läuft in acht Richtungen los. Gemeldet wird,
// wo sie hängen bleibt, obwohl auf 1500 Einheiten vor ihr (in Knie- und Brusthöhe) nichts im Weg liegt und der Boden weitergeht; Schieben (Kisten, Stuhl) zählt nicht.
// Aufruf: garfield_inspect <Daten> --sweep
std::size_t checkSweep(const garfield::world::World& world) {
    using garfield::core::Vec3;
    constexpr float kSpacing = 600.0F;
    constexpr float kSpeed = 3000.0F;
    constexpr float kStep = 1.0F / 60.0F;
    constexpr int kFrames = 60;
    constexpr int kExamples = 8;
    constexpr float kLook = 1500.0F;  // so weit muss der Weg auf Körperhöhe frei sein

    std::size_t problems = 0;
    std::printf("\nRasterprobe (Laufen):\n");
    for (const auto& level : world.levels()) {
        const int id = level->descriptor().id;
        float minX = 1e9F;
        float maxX = -1e9F;
        float minZ = 1e9F;
        float maxZ = -1e9F;
        float maxY = -1e9F;
        for (std::size_t i = 0; i < level->vertexCount(MeshKind::Collision); ++i) {
            const Vec3 v = level->vertex(MeshKind::Collision, i);
            minX = std::min(minX, v.x);
            maxX = std::max(maxX, v.x);
            minZ = std::min(minZ, v.z);
            maxZ = std::max(maxZ, v.z);
            maxY = std::max(maxY, v.y);
        }
        garfield::world::Explorer explorer(world);
        explorer.unlockAll();
        const auto col = garfield::world::CollisionWorld::fromLevel(*level);
        std::size_t placed = 0;
        std::size_t runs = 0;
        std::size_t stuck = 0;
        int shown = 0;
        for (float x = minX; x <= maxX; x += kSpacing) {
            for (float z = minZ; z <= maxZ; z += kSpacing) {
                if (!explorer.place(id, {x, maxY + 10.0F, z}) || explorer.level() != id) {
                    continue;
                }
                const Vec3 start = explorer.walker().feet;
                ++placed;
                for (int direction = 0; direction < 8; ++direction) {
                    const float angle = static_cast<float>(direction) * 0.78539816F;
                    const Vec3 heading{std::sin(angle), 0.0F, std::cos(angle)};
                    // Laufen
                    explorer.place(id, start + Vec3{0.0F, 50.0F, 0.0F});
                    const Vec3 from = explorer.walker().feet;
                    // Kisten, Stuhl und Schubladen stehen nicht im Kollisionsmesh; liegt eine auf dem Weg, ist das Halten richtig.
                    bool boxAhead = false;
                    for (const auto& box : explorer.movables().boxes(id)) {
                        const Vec3 to = box.center - from;
                        const float along = to.x * heading.x + to.z * heading.z;
                        const float across = std::abs(to.x * heading.z - to.z * heading.x);
                        const float reach = std::max(box.halfExtent.x, box.halfExtent.z) + 300.0F;
                        boxAhead = boxAhead || (along > -reach && along < kLook + reach && across < reach);
                    }
                    // Fehlt vor ihr der Boden (Kante, Treppe nach unten), hält die Figur zu Recht.
                    bool floorAhead = true;
                    for (float d = 300.0F; d <= 1200.0F; d += 300.0F) {
                        const Vec3 spot = from + heading * d;
                        floorAhead = floorAhead && explorer.lineBlocked(spot + Vec3{0.0F, 250.0F, 0.0F}, spot + Vec3{0.0F, -250.0F, 0.0F});
                    }
                    const bool freeAhead = !boxAhead && floorAhead && !explorer.lineBlocked(from + Vec3{0.0F, 400.0F, 0.0F},
                                                                 from + Vec3{0.0F, 400.0F, 0.0F} + heading * kLook) &&
                                           !explorer.lineBlocked(from + Vec3{0.0F, 150.0F, 0.0F},
                                                                 from + Vec3{0.0F, 150.0F, 0.0F} + heading * kLook);
                    bool pushed = false;
                    for (int frame = 0; frame < kFrames && explorer.level() == id; ++frame) {
                        explorer.update(heading * kSpeed, false, kStep);
                        pushed = pushed || explorer.pushing();
                    }
                    if (explorer.level() != id) {
                        continue;
                    }
                    ++runs;
                    const Vec3 moved = explorer.walker().feet - from;
                    if (freeAhead && !pushed && std::hypot(moved.x, moved.z) < 600.0F) {
                        // Odie und Zustände früherer Läufe stören; erst ein frischer Lauf entscheidet.
                        garfield::world::Explorer fresh(world);
                        fresh.unlockAll();
                        fresh.place(id, start + Vec3{0.0F, 50.0F, 0.0F});
                        const Vec3 origin = fresh.walker().feet;
                        bool freshPushed = false;
                        for (int frame = 0; frame < kFrames && fresh.level() == id; ++frame) {
                            fresh.update(heading * kSpeed, false, kStep);
                            freshPushed = freshPushed || fresh.pushing();
                        }
                        const Vec3 travelled = fresh.walker().feet - origin;
                        if (fresh.level() == id && !freshPushed && std::hypot(travelled.x, travelled.z) < 600.0F) {
                            // Ursache einordnen: Kapselwand (inkl. Türen) am Endpunkt oder Absturzkante vs. echter Hänger.
                            const Vec3 end = fresh.walker().feet;
                            const auto panels = fresh.doors().panels();
                            bool capsuleWall = false;
                            bool ledgeDrop = false;
                            for (float d = 0.0F; d <= 300.0F; d += 50.0F) {
                                const Vec3 pos = end + heading * d;
                                const Vec3 capPush = col.wallPush({pos.x, end.y + 730.0F, pos.z},
                                                                  end.y + 650.0F, 250.0F);
                                if (garfield::core::dot(capPush, capPush) > 1.0F) {
                                    capsuleWall = true;
                                }
                                for (const auto& panel : panels) {
                                    const Vec3 pp = garfield::world::panelPush(panel, pos, fresh.settings());
                                    if (garfield::core::dot(pp, pp) > 1.0F) {
                                        capsuleWall = true;
                                    }
                                }
                                const auto fl = col.floorBelow({pos.x, end.y + 480.0F, pos.z}, 1500.0F);
                                if (!fl || end.y - *fl > 480.0F) {
                                    ledgeDrop = true;
                                }
                            }
                            for (float d = 300.0F; d <= 1200.0F; d += 300.0F) {
                                const Vec3 pos = origin + heading * d;
                                const auto fl = col.floorBelow({pos.x, origin.y + 480.0F, pos.z}, 1500.0F);
                                if (!fl || origin.y - *fl > 480.0F) {
                                    ledgeDrop = true;
                                }
                            }
                            if (!capsuleWall && !ledgeDrop) {
                                ++stuck;
                            }
                            if (shown < kExamples) {
                                ++shown;
                                const char* reason = capsuleWall ? "Kapselwand/Möbelkante"
                                                   : ledgeDrop   ? "Absturzkante"
                                                                 : "ECHTER Hänger";
                                std::printf("    %s: Level %d bei %6.0f %6.0f %6.0f Richtung %d, %4.0f weit\n",
                                            reason, id, origin.x, origin.y, origin.z, direction,
                                            std::hypot(travelled.x, travelled.z));
                            }
                        }
                    }                    explorer.place(id, start + Vec3{0.0F, 50.0F, 0.0F});
                }
            }
        }
        std::printf("  Level %2d: %4zu Standorte, %5zu Läufe, davon hängend %3zu\n",
                    id, placed, runs, stuck);
        problems += stuck;
    }
    return problems;
}
int main(int argc, char** argv) {
    const std::filesystem::path data = argc > 1 ? argv[1] : "extracted/DATA";
    const std::string_view mode = argc > 2 ? argv[2] : "";
    const bool sweep = mode == "--sweep";
    const bool propsOnly = mode == "--props";
    if (mode == "--chars") {
        return checkCharacter(data) == 0 ? 0 : 2;
    }
    try {
        garfield::world::World world;
        std::size_t bspMisses = 0;
        for (const auto& descriptor : garfield::world::levelCatalog()) {
            auto& level = world.load(descriptor, data);
            if (!propsOnly) {
                printLevel(level);
                printModels(level);
                printTextures(level);
            }
            bspMisses += checkBsp(level);
        }

        if (sweep) {
            return checkSweep(world) == 0 ? 0 : 2;
        }
        if (propsOnly) {
            return (checkProps(world) + checkPropBounds(world)) == 0 ? 0 : 2;
        }
        const auto report = world.portals();
        std::printf("\n%zu Portalverbindungen:\n", report.links.size());
        for (const auto& link : report.links) {
            std::printf("  %-14s %2d <-> %2d\n", link.name.c_str(), link.levelA, link.levelB);
        }
        for (const auto& name : report.unmatched) {
            std::printf("  ohne Gegenstück: %s\n", name.c_str());
        }
        // Nacheinander, damit die Berichte in fester Reihenfolge erscheinen.
        std::size_t blocked = checkTransitions(world);
        blocked += checkKeys(world);
        blocked += checkProgress(world);
        blocked += checkProps(world);
        blocked += checkPropBounds(world);
        blocked += checkSounds(data / "AUDIO");
        blocked += checkCharacter(data);
        return report.unmatched.empty() && bspMisses == 0 && blocked == 0 ? 0 : 2;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Fehler: %s\n", error.what());
        return 1;
    }
}

#include "world/explorer.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <utility>

#include "core/text.h"

namespace garfield::world {
namespace {

using core::Vec3;

constexpr float kChestReach = 1800.0F;  // waagerecht bis zum Scharnier des Deckels (selbst gewählt)
constexpr float kLidSeconds = 0.7F;
constexpr float kDoorHalfWidth = 1200.0F;   // seitlich von der Portalmitte
constexpr float kDoorDepth = 2000.0F;       // so weit hinter der Linie zählt ein Übertritt noch
constexpr float kDoorHalfHeight = 1800.0F;
constexpr float kDoorMargin = 100.0F;       // Hysterese gegen Hin- und Herspringen
constexpr float kDoorReach = 1200.0F;       // so nah an der Linie öffnet Dagegenlaufen die Tür
constexpr float kPushHalfWidth = 900.0F;
constexpr float kArrivalSearch = 800.0F;    // Bodensuche über einem PLAY-Punkt
constexpr float kSeamless = 1200.0F;         // so weit darf der Boden im Ziel abweichen
constexpr float kGrabReach = 600.0F;        // waagerechter Abstand zum Festhalten an einer Stange
constexpr float kGrabBelow = 300.0F;        // so weit unter ihrem Fuß geht das noch
constexpr float kPostGap = 330.0F;          // Abstand der Figur zur Achse
constexpr float kClimbSpeed = 1500.0F;      // Einheiten pro Sekunde
constexpr float kClimbTurn = 2.0F;          // Bogenmaß pro Sekunde um die Stange
constexpr float kPickupReach = 500.0F;      // waagerechter Abstand zum Aufheben eines Gegenstands
constexpr float kPickupStretch = 700.0F;    // so weit greift sie, wenn nichts dazwischen ist
constexpr float kPickupBelow = 200.0F;      // so weit darf er unter den Füßen liegen
constexpr float kPickupAbove = 300.0F;      // so weit über dem Kopf
constexpr float kGeneratorReach = 1500.0F;  // waagerechter Abstand zum Benutzen eines Spenders
constexpr float kGeneratorHeight = 2000.0F;
// Staubsauger, aus 0x35EA00/0x35EEC0: Saugkraft 0 bis 100, 200 je Sekunde; der Strahl reicht 20 Einheiten je
// Kraftpunkt vor die Düse, die etwa 350 vor und 650 über den Füßen sitzt.
constexpr float kSuctionFull = 100.0F;
constexpr float kSuctionRamp = 200.0F;
constexpr float kSpiderSuction = 85.0F;
constexpr float kReachPerSuction = 20.0F;
constexpr float kNozzleForward = 350.0F;
constexpr float kNozzleHeight = 650.0F;
constexpr float kVacuumCone = 0.7F;         // Kosinus des halben Öffnungswinkels, waagerecht
constexpr float kVacuumUnder = 1200.0F;     // so nah darunter zählt die Richtung nicht
constexpr float kKnockSpeed = 3500.0F;      // Rückstoß nach einer Spinne
constexpr float kKnockSeconds = 0.35F;
constexpr float kOdieKnockSpeed = 2500.0F;  // Odie rempelt die Figur an (Nachricht 8 im Programm)
constexpr float kOdieKnockSeconds = 0.2F;
constexpr float kPuzzleReach = 2200.0F;
constexpr float kAerialReach = 1600.0F;
constexpr float kAerialHeight = 3000.0F;
constexpr float kTalkReach = 1600.0F;  // waagerechter Abstand zum Ansprechen
constexpr float kTalkHeight = 1500.0F;
constexpr float kCallHeight = 5000.0F;  // Arlene sitzt im Baumhaus; Garfield ruft hinauf

struct Portal {
    std::string name;
    int level = 0;
    int target = 0;
    Vec3 position;
    Vec3 size;
    float yawDegrees = 0.0F;
    std::optional<Vec3> play;
    std::optional<Vec3> path;
    std::string door;

    bool isBox() const { return size.x > 0.0F && size.y > 0.0F && size.z > 0.0F; }
};

std::string_view roomOfKey(std::string_view key) {
    if (core::equalsIgnoreCase(key, "BaseKey")) return "base.ape";
    if (core::equalsIgnoreCase(key, "Bkey")) return "lounge/lounge.ape";
    if (core::equalsIgnoreCase(key, "SBkey")) return "utility/utility.ape";
    if (core::equalsIgnoreCase(key, "GRkey")) return "landing/landing.ape";
    if (core::equalsIgnoreCase(key, "GAkey")) return "master/masterbd.ape";
    if (core::equalsIgnoreCase(key, "BGkey")) return "smallbed/smallbed.ape";
    if (core::equalsIgnoreCase(key, "BLkey")) return "attic1.ape";
    if (core::equalsIgnoreCase(key, "GHkey")) return "ape/garage.ape";
    if (core::equalsIgnoreCase(key, "ATkey")) return "games.ape";
    if (core::equalsIgnoreCase(key, "MBkey")) return "den.ape";
    return {};
}

bool isSlotItem(PickupKind kind) { return kind == PickupKind::Item; }

std::optional<Vec3> flatDirection(Vec3 v) {
    const float length = std::hypot(v.x, v.z);
    if (length < 1.0F) {
        return std::nullopt;
    }
    return Vec3{v.x / length, 0.0F, v.z / length};
}

std::vector<Portal> findPortals(const World& world) {
    std::vector<Portal> portals;
    for (const auto& level : world.levels()) {
        const auto checkpoint = [&level](std::optional<std::string_view> name) -> std::optional<Vec3> {
            if (!name || name->empty()) {
                return std::nullopt;
            }
            for (std::size_t i = 0; i < level->objectCount(); ++i) {
                const auto placement = level->placement(i);
                if (placement.type == "CHECKPOINT" && placement.name == *name) {
                    return placement.position;
                }
            }
            return std::nullopt;
        };
        for (std::size_t i = 0; i < level->objectCount(); ++i) {
            const auto placement = level->placement(i);
            if (placement.type != "AI_PORTAL" || !placement.position) {
                continue;
            }
            const auto target = placement.source->number("LEVEL");
            if (!target) {
                continue;
            }
            Portal portal;
            portal.name = placement.name;
            portal.level = level->descriptor().id;
            portal.target = static_cast<int>(*target);
            portal.position = *placement.position;
            portal.size = placement.size.value_or(Vec3{});
            portal.yawDegrees = placement.localRotation.value_or(Vec3{}).y + placement.rootYawDegrees;
            portal.play = checkpoint(placement.source->text("PLAY"));
            portal.path = checkpoint(placement.source->text("PATH"));
            for (std::size_t k = 0; k < level->objectCount(); ++k) {
                const auto door = level->placement(k);
                if (door.type == "AI_LOCKEDDOOR" && door.source->text("PORT") == portal.name) {
                    portal.door = door.name;
                }
            }
            portals.push_back(std::move(portal));
        }
    }
    return portals;
}

}  // namespace

std::vector<Transition> findTransitions(const World& world) {
    const auto portals = findPortals(world);
    std::vector<Transition> transitions;
    for (const auto& portal : portals) {
        const auto partner = std::ranges::find_if(portals, [&portal](const Portal& other) {
            return other.name == portal.name && other.level == portal.target && other.target == portal.level;
        });
        if (partner == portals.end() || !portal.play || !partner->play) {
            continue;
        }
        Transition transition;
        transition.name = portal.name;
        transition.from = portal.level;
        transition.to = portal.target;
        transition.arrival = *partner->play;
        transition.center = portal.position;
        transition.door = portal.door;

        if (portal.isBox()) {
            // Treppe: Das Spiel schickt die Figur von hier zum PATH-Punkt.
            const auto direction = portal.path ? flatDirection(*portal.path - portal.position) : std::nullopt;
            if (!direction) {
                continue;
            }
            transition.isBox = true;
            transition.half = portal.size * 0.5F;
            transition.direction = *direction;
        } else if (partner->isBox()) {
            // Zugang zu einer Treppe: Die Linie liegt am Portal selbst.
            const auto direction = flatDirection(portal.position - *portal.play);
            if (!direction) {
                continue;
            }
            transition.direction = *direction;
        } else {
            // Tür: Die Linie liegt mittig zwischen den PLAY-Punkten beider Seiten, ROT gibt ihre
            // Ausrichtung vor.
            const float radians = portal.yawDegrees * std::numbers::pi_v<float> / 180.0F;
            Vec3 facing{std::sin(radians), 0.0F, std::cos(radians)};
            const Vec3 across = *partner->play - *portal.play;
            if (core::dot(facing, across) < 0.0F) {
                facing = facing * -1.0F;
            }
            const Vec3 middle = (*portal.play + *partner->play) * 0.5F;
            transition.direction = facing;
            transition.center = portal.position + facing * core::dot(middle - portal.position, facing);
        }
        transitions.push_back(std::move(transition));
    }
    return transitions;
}

namespace {

std::vector<DoorCopy> allDoors(const World& world) {
    std::vector<DoorCopy> doors;
    for (const auto& level : world.levels()) {
        std::ranges::move(findDoors(*level), std::back_inserter(doors));
    }
    return doors;
}

}  // namespace

Explorer::Explorer(const World& world) : transitions_(findTransitions(world)), doors_(allDoors(world)) {
    std::vector<ReturnSpot> spots;
    std::vector<MovableCopy> movables;
    std::vector<BallCopy> balls;
    for (const auto& level : world.levels()) {
        std::ranges::move(findMovables(*level), std::back_inserter(movables));
        std::ranges::move(findDecor(*level), std::back_inserter(decor_));
        std::ranges::move(findBalls(*level), std::back_inserter(balls));
        std::ranges::move(findReturnSpots(*level), std::back_inserter(spots));
        std::ranges::move(findPickups(*level), std::back_inserter(pickups_));
        std::ranges::move(findClimbPosts(*level), std::back_inserter(posts_));
        for (auto& creature : findCreatures(*level)) {
            if (creature.kind == CreatureKind::Spider) {
                const Vec3 home = creature.position;
                spiders_.push_back({std::move(creature), home});
            } else if (creature.kind == CreatureKind::Odie) {
                odies_.push_back({std::move(creature)});
            } else {
                creatures_.push_back(std::move(creature));
            }
        }
        for (std::size_t i = 0; i < level->objectCount(); ++i) {
            const auto placement = level->placement(i);
            const auto className = placement.source->text("CLASSNAME");
            if (className && placement.position && core::equalsIgnoreCase(*className, "AI_AERIAL")) {
                aerial_ = {level->descriptor().id, *placement.position};
            } else if (className && placement.position && core::equalsIgnoreCase(*className, "AI_jigpuzzle")) {
                puzzleTable_ = {level->descriptor().id, *placement.position};
            } else if (className && placement.position && core::equalsIgnoreCase(*className, "AI_CLIVE")) {
                creatures_.push_back({"Clive", CreatureKind::Clive, level->descriptor().id, *placement.position});
            }
        }
        if (auto track = level->raceTrack(); !track.empty()) {
            raceTrack_ = std::move(track);
        }
        grounds_.push_back({level->descriptor().id, CollisionWorld::fromLevel(*level)});
        for (std::size_t i = 0; i < level->vertexCount(MeshKind::Collision); ++i) {
            lowest_ = std::min(lowest_, level->vertex(MeshKind::Collision, i).y);
        }
    }
    for (std::size_t i = 0; i < odies_.size();) {
        const auto* collision = collisionOf(odies_[i].creature.level);
        if (collision && placeOdie(odies_[i], *collision, odies_[i].creature.position, static_cast<std::uint32_t>(i + 1))) {
            ++i;
        } else {
            odies_.erase(odies_.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    errands_ = Errands(std::move(spots));
    movables_ = MovableSet(std::move(movables));
    balls_ = BallSet(std::move(balls));
    lid_.assign(decor_.size(), {});
    chests_.assign(decor_.size(), {});
    taken_.resize(pickups_.size());
    dropped_.resize(pickups_.size());
    inChest_.resize(pickups_.size());
    for (const auto& item : pickups_) {
        bool hideKey = false;
        if (item.kind == PickupKind::Key) {
            const auto room = roomOfKey(item.name);
            hideKey = !room.empty() && std::ranges::any_of(errands_.spots(), [room](const ReturnSpot& s) {
                return core::equalsIgnoreCase(s.room, room);
            });
        }
        hidden_.push_back(item.generated || item.reward || hideKey);
    }
    // Nur sperren, wenn der passende Schlüssel auch geladen ist.
    for (const auto& lock : locks()) {
        const auto isItsKey = [&lock](const Pickup& item) {
            return item.kind == PickupKind::Key && item.name == lock.key;
        };
        if (std::ranges::any_of(pickups_, isItsKey)) {
            doors_.setLocked(lock.door, true);
        }
    }
}

Vec3 Explorer::pickupOffset(std::size_t index) const {
    const auto& item = pickups_.at(index);
    if (dropped_[index]) {
        return dropped_[index]->second - item.position;
    }
    return item.kind == PickupKind::Windup ? windupOffset(item.type, index, elapsed_) : Vec3{};
}

std::size_t Explorer::windupsLeft() const {
    std::size_t left = 0;
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        left += pickups_[i].kind == PickupKind::Windup && !taken_[i] ? 1 : 0;
    }
    return left;
}

bool Explorer::fixAerial() {
    if (aerialFixed_ || !aerial_ || aerial_->first != level_) {
        return false;
    }
    const Vec3 offset = aerial_->second - walker_.feet;
    if (std::hypot(offset.x, offset.z) > kAerialReach || std::abs(offset.y) > kAerialHeight) {
        return false;
    }
    aerialFixed_ = true;
    return true;
}

bool Explorer::atPuzzleTable() const {
    if (!puzzleTable_ || puzzleTable_->first != level_) {
        return false;
    }
    const Vec3 offset = puzzleTable_->second - walker_.feet;
    return std::hypot(offset.x, offset.z) <= kPuzzleReach && std::abs(offset.y) <= kAerialHeight;
}

void Explorer::updateMotion(float seconds) {
    elapsed_ += seconds;
    if (!race_) {  // im Wettrennen läuft Odie als Gegner
        for (auto& odie : odies_) {
            const auto* collision = collisionOf(odie.creature.level);
            if (!collision) {
                continue;
            }
            const bool here = odie.creature.level == level_;
            if (updateOdie(odie, *collision, here ? &walker_.feet : nullptr, doors_.panels(), seconds, odieTamed_) &&
                knockSeconds_ <= 0.0F) {
                const auto away = flatDirection((walker_.feet - odie.creature.position) * 1000.0F);
                knock_ = away.value_or(Vec3{1.0F, 0.0F, 0.0F}) * kOdieKnockSpeed;
                knockSeconds_ = kOdieKnockSeconds;
                odieEvents_.push_back(OdieEvent::Bumped);
            }
        }
    }
    for (std::size_t i = 0; i < spiders_.size(); ++i) {
        auto& spider = spiders_[i];
        if (spider.gone) {
            continue;
        }
        moveSpider(spider, spider.creature.level == level_ ? &walker_.feet : nullptr, i, seconds, elapsed_);
        if (knockSeconds_ <= 0.0F && spider.creature.level == level_ &&
            spiderTouches(spider, walker_.feet, settings_.height)) {
            const auto away = flatDirection((walker_.feet - spider.creature.position) * 1000.0F);
            knock_ = away.value_or(Vec3{1.0F, 0.0F, 0.0F}) * kKnockSpeed;
            knockSeconds_ = kKnockSeconds;
            spiderHit_ = true;
        }
    }
}

bool Explorer::present(const Creature& creature) const {
    if (creature.kind != CreatureKind::Nermal) {
        return true;
    }
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (pickups_[i].kind == PickupKind::Parcel && pickups_[i].level == creature.level && !taken_[i]) {
            return false;
        }
    }
    return true;
}

bool Explorer::kickOdie(Vec3 facing) {
    for (auto& odie : odies_) {
        if (odie.creature.level == level_ && !race_ && world::kickOdie(odie, walker_.feet, facing)) {
            odieEvents_.push_back(OdieEvent::Kicked);
            return true;
        }
    }
    return false;
}

bool Explorer::kickSpider(Vec3 facing) {
    for (auto& spider : spiders_) {
        if (spider.creature.level == level_ && world::kickSpider(spider, walker_.feet, facing)) {
            return true;
        }
    }
    return false;
}

bool Explorer::reaches(const Pickup& item) const {
    const Vec3 offset = item.position - walker_.feet;
    const float distance = std::hypot(offset.x, offset.z);
    if (distance > kPickupStretch || offset.y < -kPickupBelow || offset.y > settings_.height + kPickupAbove) {
        return false;
    }
    if (distance <= kPickupReach) {
        return true;
    }
    // Hineingreifen, etwa in ein Fach, das für die Figur zu niedrig ist.
    const Vec3 chest = walker_.feet + Vec3{0.0F, settings_.height * 0.5F, 0.0F};
    return !lineBlocked(chest, item.position);
}

bool Explorer::lineBlocked(Vec3 from, Vec3 to) const {
    const auto* collision = collisionOf(level_);
    return !collision || collision->blocks(from, to) ||
           std::ranges::any_of(doors_.panels(),
                               [&](const Panel& panel) { return panelBlocks(panel, from, to); });
}

std::optional<Vec3> Explorer::postAxis() const {
    return post_ ? std::optional(posts_[*post_].axis) : std::nullopt;
}

void Explorer::collectPickups() {
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (taken_[i] || hidden_[i]) {
            continue;
        }
        const int itemLevel = dropped_[i] ? dropped_[i]->first : pickups_[i].level;
        if (itemLevel != level_) {
            continue;
        }
        if (dropped_[i] && dropCooldown_ > 0.0F) {
            continue;
        }
        auto item = pickups_[i];
        item.position = item.position + pickupOffset(i);
        if (!reaches(item) || (item.kind == PickupKind::Item && !errands_.wants(item.name)) || !canTake(i)) {
            continue;
        }
        take(i);
    }
    if (!errands_.deliver(level_, walker_.feet, [this](std::string_view item) { return carries(item); }).empty()) {
        updateRoomKeys();
    }
}

void Explorer::revealKeys() {
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (pickups_[i].kind == PickupKind::Key && !taken_[i]) {
            hidden_[i] = false;
        }
    }
}

void Explorer::updateRoomKeys() {
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (pickups_[i].kind != PickupKind::Key || !hidden_[i] || taken_[i]) {
            continue;
        }
        const auto room = roomOfKey(pickups_[i].name);
        if (room.empty()) {
            continue;
        }
        bool anySpot = false;
        bool allFilled = true;
        for (std::size_t s = 0; s < errands_.spots().size(); ++s) {
            if (core::equalsIgnoreCase(errands_.spots()[s].room, room)) {
                anySpot = true;
                if (!errands_.isFilled(s)) {
                    allFilled = false;
                    break;
                }
            }
        }
        if (anySpot && allFilled) {
            hidden_[i] = false;
        }
    }
}

void Explorer::reveal(std::string_view reward) {
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (pickups_[i].reward && !taken_[i] && core::equalsIgnoreCase(pickups_[i].name, reward) &&
            !errands_.delivered(reward)) {
            hidden_[i] = false;
        }
    }
}

bool Explorer::inSuction(Vec3 target, Vec3 nozzle, const std::optional<Vec3>& facing) const {
    const Vec3 offset = target - nozzle;
    const float aside = std::hypot(offset.x, offset.z);
    if (offset.y < -settings_.height) {
        return false;
    }
    if (aside > kVacuumUnder &&
        (!facing || core::dot(*facing, Vec3{offset.x, 0.0F, offset.z}) < aside * kVacuumCone)) {
        return false;
    }
    // Kurz vor dem Ziel enden, damit die Unterlage des Gegenstands nicht im Weg ist.
    return !lineBlocked(nozzle, nozzle + offset * 0.92F);
}

std::size_t Explorer::vacuum(Vec3 facing, bool held, float seconds) {
    suction_ = std::clamp(suction_ + (held ? kSuctionRamp : -kSuctionRamp) * seconds, 0.0F, kSuctionFull);
    if (!held || suction_ <= 0.0F) {
        return 0;
    }
    const auto flat = flatDirection(facing * 1000.0F);
    const Vec3 nozzle = walker_.feet + Vec3{0.0F, kNozzleHeight, 0.0F};
    float nearest = kNozzleForward + kReachPerSuction * suction_;
    std::optional<std::size_t> pickup;
    Spider* spiderHit = nullptr;
    const auto closer = [&](Vec3 target) {
        const Vec3 offset = target - nozzle;
        const float distance = std::sqrt(core::dot(offset, offset));
        if (distance > nearest || !inSuction(target, nozzle, flat)) {
            return false;
        }
        nearest = distance;
        return true;
    };
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        const auto& item = pickups_[i];
        const int itemLevel = dropped_[i] ? dropped_[i]->first : item.level;
        if (taken_[i] || hidden_[i] || itemLevel != level_ || item.kind == PickupKind::Parcel ||
            (item.kind == PickupKind::Item && !errands_.wants(item.name)) || !canTake(i)) {
            continue;
        }
        if (closer(item.position + pickupOffset(i))) {
            pickup = i;
        }
    }
    if (suction_ > kSpiderSuction) {
        for (auto& spider : spiders_) {
            if (!spider.gone && spider.creature.level == level_ && closer(spider.creature.position)) {
                spiderHit = &spider;
                pickup.reset();
            }
        }
    }
    if (spiderHit) {
        spiderHit->gone = true;
        return 1;
    }
    if (pickup) {
        take(*pickup);
        return 1;
    }
    for (std::size_t d = 0; d < decor_.size(); ++d) {
        if (decor_[d].kind == DecorKind::Picture && decor_[d].level == level_ && !lid_[d].opening &&
            closer(decor_[d].pivot)) {
            lid_[d].opening = true;
            return 1;
        }
    }
    return 0;
}
Talk Explorer::talk() {
    for (const auto& creature : creatures_) {
        const Vec3 offset = creature.position - walker_.feet;
        if (creature.level != level_ || !present(creature) || std::hypot(offset.x, offset.z) > kTalkReach ||
            std::abs(offset.y) > (creature.kind == CreatureKind::Arlene ? kCallHeight : kTalkHeight)) {
            continue;
        }
        if (creature.kind == CreatureKind::Arlene) {
            if (arlene_.done()) {
                reveal("KIsauce");
                return Talk::ArleneDone;
            }
            if (!arlene_.handOver([this](std::string_view flower) { return carries(flower); })) {
                return Talk::ArleneAsks;
            }
            if (!arlene_.done()) {
                return Talk::ArleneThanks;
            }
            reveal("KIsauce");
            return Talk::ArleneRewards;
        }
        if (creature.kind == CreatureKind::Clive) {
            return windupsLeft() == 0 ? Talk::CliveThanks : Talk::CliveAsks;
        }
        if (creature.kind == CreatureKind::Nermal && !raceTrack_.empty()) {
            if (race_) {
                return Talk::RaceRunning;
            }
            raceSeed_ = raceSeed_ * 1664525U + 1013904223U;
            race_.emplace(raceTrack_, raceSeed_);
            raceResult_.reset();
            // Alle stellen sich an der Startlinie auf; die Gegner stehen schon dort.
            place(level_, splinePoint(raceTrack_, 0.0F) + Vec3{0.0F, kArrivalSearch, 0.0F});
            return Talk::RaceStarts;
        }
    }
    return Talk::Nobody;
}

void Explorer::updateRace(float seconds) {
    if (!race_) {
        return;
    }
    race_->update(walker_.feet, seconds);
    if (race_->state() != Race::State::Won && race_->state() != Race::State::Lost) {
        return;
    }
    raceResult_ = race_->state();
    if (race_->state() == Race::State::Won) {
        raceWon_ = true;
        reveal("KIpasta");
    }
    race_.reset();
}

std::optional<Race::State> Explorer::takeRaceResult() {
    return std::exchange(raceResult_, std::nullopt);
}

bool Explorer::canTake(std::size_t index) const {
    return !isSlotItem(pickups_[index].kind) || slotCount() < kMaxCarried;
}

void Explorer::take(std::size_t index) {
    taken_[index] = true;
    hidden_[index] = false;
    dropped_[index].reset();
    inChest_[index] = false;
    for (const auto& lock : locks()) {
        if (pickups_[index].kind == PickupKind::Key && lock.key == pickups_[index].name) {
            doors_.setLocked(lock.door, false);
        }
    }
}

SaveState Explorer::save() const {
    SaveState state;
    state.level = level_;
    state.feet = walker_.feet;
    state.unlockedAll = unlockedAll_;
    std::vector<std::string> delivered;
    for (std::size_t i = 0; i < errands_.spots().size(); ++i) {
        const auto& item = errands_.spots()[i].item;
        if (errands_.isFilled(i) && std::ranges::find(delivered, item) == delivered.end()) {
            delivered.push_back(item);
        }
    }
    state.delivered = std::move(delivered);
    for (std::size_t d = 0; d < chests_.size(); ++d) {
        for (const auto& item : chests_[d]) {
            state.chest.push_back({decor_[d].name, item});
        }
    }
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (dropped_[i]) {
            state.dropped.push_back({dropped_[i]->first, pickups_[i].name, dropped_[i]->second});
        }
    }
    state.arlene = arlene_.stage();
    state.raceWon = raceWon_;
    state.aerialFixed = aerialFixed_;
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if ((pickups_[i].generated || pickups_[i].reward || pickups_[i].kind == PickupKind::Key) &&
            !hidden_[i] && !taken_[i]) {
            state.revealed.push_back({pickups_[i].level, pickups_[i].name});
        }
    }
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (taken_[i]) {
            state.taken.push_back({pickups_[i].level, pickups_[i].name});
        }
    }
    state.movables = movables_.travelled();
    return state;
}

bool Explorer::restore(const SaveState& state) {
    for (const auto& saved : state.taken) {
        for (std::size_t i = 0; i < pickups_.size(); ++i) {
            if (pickups_[i].level == saved.level && pickups_[i].name == saved.name) {
                take(i);
            }
        }
    }
    for (const auto& item : state.delivered) {
        errands_.fill(item);
    }
    for (auto& box : chests_) {
        box.clear();
    }
    for (const auto& entry : state.chest) {
        std::optional<std::size_t> targetChest;
        for (std::size_t d = 0; d < decor_.size(); ++d) {
            if (decor_[d].kind == DecorKind::ChestLid && core::equalsIgnoreCase(decor_[d].name, entry.chest)) {
                targetChest = d;
                break;
            }
        }
        if (!targetChest) {
            for (std::size_t d = 0; d < decor_.size(); ++d) {
                if (decor_[d].kind == DecorKind::ChestLid) {
                    targetChest = d;
                    break;
                }
            }
        }
        if (!targetChest || chests_[*targetChest].size() >= kMaxChest) {
            continue;
        }
        for (std::size_t i = 0; i < pickups_.size(); ++i) {
            if (taken_[i] && !inChest_[i] && core::equalsIgnoreCase(pickups_[i].name, entry.item)) {
                inChest_[i] = true;
                chests_[*targetChest].push_back(entry.item);
                break;
            }
        }
    }
    for (const auto& drop : state.dropped) {
        for (std::size_t i = 0; i < pickups_.size(); ++i) {
            if (core::equalsIgnoreCase(pickups_[i].name, drop.name)) {
                taken_[i] = false;
                inChest_[i] = false;
                hidden_[i] = false;
                dropped_[i] = {drop.level, drop.position};
                break;
            }
        }
    }
    for (const auto& saved : state.revealed) {
        for (std::size_t i = 0; i < pickups_.size(); ++i) {
            if (pickups_[i].level == saved.level && pickups_[i].name == saved.name) {
                hidden_[i] = false;
            }
        }
    }
    arlene_.setStage(state.arlene);
    raceWon_ = state.raceWon;
    aerialFixed_ = state.aerialFixed;
    for (const auto& [name, distance] : state.movables) {
        movables_.setTravelled(name, distance);
    }
    updateRoomKeys();
    if (state.unlockedAll) {
        unlockAll();
    }
    return place(state.level, state.feet + Vec3{0.0F, settings_.stepHeight, 0.0F});
}

bool Explorer::carries(std::string_view item) const {
    if (errands_.delivered(item) || arlene_.hasReceived(item)) {
        return false;
    }
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        const bool portable = pickups_[i].kind == PickupKind::Item || pickups_[i].kind == PickupKind::Flower;
        if (taken_[i] && !inChest_[i] && portable && core::equalsIgnoreCase(pickups_[i].name, item)) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> Explorer::carried() const {
    std::vector<std::string> items;
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        const bool portable = pickups_[i].kind == PickupKind::Item || pickups_[i].kind == PickupKind::Flower;
        if (taken_[i] && !inChest_[i] && portable && !errands_.delivered(pickups_[i].name) &&
            !arlene_.hasReceived(pickups_[i].name)) {
            items.push_back(pickups_[i].name);
        }
    }
    return items;
}

std::vector<std::string> Explorer::slotItems() const {
    std::vector<std::string> items;
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (taken_[i] && !inChest_[i] && isSlotItem(pickups_[i].kind) && !errands_.delivered(pickups_[i].name)) {
            items.push_back(pickups_[i].name);
        }
    }
    return items;
}

void Explorer::selectSlot(std::size_t slot) {
    const auto count = slotCount();
    selectedSlot_ = count == 0 ? 0 : std::min(slot, count - 1);
}

void Explorer::cycleSlot() {
    const auto count = slotCount();
    selectedSlot_ = count == 0 ? 0 : (selectedSlot_ + 1) % count;
}

const std::vector<std::string>& Explorer::chest() const {
    static const std::vector<std::string> kEmpty;
    return activeChest_ < chests_.size() ? chests_[activeChest_] : kEmpty;
}

bool Explorer::dropSelected() {
    const auto items = slotItems();
    if (items.empty()) {
        return false;
    }
    const std::size_t slot = std::min(selectedSlot_, items.size() - 1);
    const std::string& target = items[slot];
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (taken_[i] && !inChest_[i] && isSlotItem(pickups_[i].kind) &&
            core::equalsIgnoreCase(pickups_[i].name, target)) {
            taken_[i] = false;
            dropped_[i] = {level_, walker_.feet + Vec3{0.0F, 150.0F, 0.0F}};
            dropCooldown_ = 1.5F;
            if (selectedSlot_ > 0 && selectedSlot_ >= items.size() - 1) {
                --selectedSlot_;
            }
            return true;
        }
    }
    return false;
}

bool Explorer::storeInChest(std::size_t slot) {
    if (activeChest_ >= chests_.size() || chests_[activeChest_].size() >= kMaxChest) {
        return false;
    }
    const auto items = slotItems();
    if (slot >= items.size()) {
        return false;
    }
    const std::string& target = items[slot];
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (taken_[i] && !inChest_[i] && isSlotItem(pickups_[i].kind) &&
            core::equalsIgnoreCase(pickups_[i].name, target)) {
            inChest_[i] = true;
            chests_[activeChest_].push_back(pickups_[i].name);
            if (selectedSlot_ > 0 && selectedSlot_ >= items.size() - 1) {
                --selectedSlot_;
            }
            return true;
        }
    }
    return false;
}

bool Explorer::takeFromChest(std::size_t index) {
    if (activeChest_ >= chests_.size()) {
        return false;
    }
    auto& box = chests_[activeChest_];
    if (index >= box.size() || slotCount() >= kMaxCarried) {
        return false;
    }
    const std::string target = box[index];
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        if (taken_[i] && inChest_[i] && core::equalsIgnoreCase(pickups_[i].name, target)) {
            inChest_[i] = false;
            box.erase(box.begin() + static_cast<std::ptrdiff_t>(index));
            return true;
        }
    }
    return false;
}

bool Explorer::useGenerator() {
    bool used = false;
    for (std::size_t i = 0; i < pickups_.size(); ++i) {
        const auto& item = pickups_[i];
        const Vec3 offset = item.position - walker_.feet;
        if (hidden_[i] && item.generated && item.level == level_ &&
            std::hypot(offset.x, offset.z) <= kGeneratorReach &&
            offset.y >= 0.0F && offset.y <= kGeneratorHeight) {
            hidden_[i] = false;
            used = true;
        }
    }
    return used;
}

const CollisionWorld* Explorer::collisionOf(int level) const {
    const auto found = std::ranges::find_if(grounds_, [level](const Ground& g) { return g.level == level; });
    return found == grounds_.end() ? nullptr : &found->collision;
}

bool Explorer::place(int level, Vec3 position) {
    const auto* collision = collisionOf(level);
    if (!collision) {
        return false;
    }
    const auto floor = collision->floorBelow(position, 1.0e6F);
    if (!floor) {
        return false;
    }
    if (level != level_) {
        suction_ = 0.0F;
    }
    level_ = level;
    post_.reset();
    walker_ = {{position.x, *floor, position.z}, 0.0F, true};
    lastSafe_ = walker_.feet;
    return true;
}

bool Explorer::placeBelow(Vec3 eye, const std::vector<int>& candidates) {
    std::optional<std::pair<float, int>> best;
    for (const int level : candidates) {
        const auto* collision = collisionOf(level);
        const auto floor = collision ? collision->floorBelow(eye, 1.0e6F) : std::nullopt;
        if (floor && (!best || *floor > best->first)) {
            best = {*floor, level};
        }
    }
    return best && place(best->second, eye);
}

bool Explorer::toggleClimb() {
    if (post_) {
        post_.reset();
        walker_.verticalSpeed = 0.0F;
        return true;
    }
    float nearest = kGrabReach;
    for (std::size_t i = 0; i < posts_.size(); ++i) {
        const auto& post = posts_[i];
        const Vec3 offset = walker_.feet - post.axis;
        const float distance = std::hypot(offset.x, offset.z);
        if (post.level == level_ && distance <= nearest && walker_.feet.y >= post.bottom - kGrabBelow &&
            walker_.feet.y <= post.top) {
            nearest = distance;
            post_ = i;
            postAngle_ = std::atan2(offset.z, offset.x);
        }
    }
    if (!post_) {
        return false;
    }
    holdOnPost();
    return true;
}

void Explorer::holdOnPost() {
    const auto& post = posts_[*post_];
    walker_.feet.x = post.axis.x + kPostGap * std::cos(postAngle_);
    walker_.feet.z = post.axis.z + kPostGap * std::sin(postAngle_);
    walker_.verticalSpeed = 0.0F;
    walker_.grounded = false;
}

void Explorer::climb(float up, float around, bool jump, float seconds) {
    const auto* collision = collisionOf(level_);
    if (!post_ || !collision) {
        return;
    }
    doors_.update(seconds, walker_.feet, settings_);
    if (jump) {
        post_.reset();
        walker_.verticalSpeed = settings_.jumpSpeed;
        return;
    }
    updateRace(seconds);
    updateMotion(seconds);
    const auto& post = posts_[*post_];
    postAngle_ += around * kClimbTurn * seconds;
    walker_.feet.y = std::min(walker_.feet.y + up * kClimbSpeed * seconds, post.top);
    holdOnPost();
    // Unten angekommen: wieder auf den Boden stellen.
    const auto floor = collision->floorBelow(walker_.feet + Vec3{0.0F, settings_.stepHeight, 0.0F},
                                             settings_.stepHeight);
    if (up < 0.0F && floor && walker_.feet.y <= *floor) {
        walker_.feet.y = *floor;
        walker_.grounded = true;
        post_.reset();
    } else if (walker_.feet.y < post.bottom - kGrabBelow) {
        post_.reset();
    }
    collectPickups();
}

Vec3 Explorer::eye() const { return walker_.feet + Vec3{0.0F, settings_.eyeHeight, 0.0F}; }

Explorer::Contact Explorer::contact(const Transition& transition, Vec3 before, Vec3 intended) const {
    const Vec3 rise{0.0F, settings_.height * 0.5F, 0.0F};
    const Vec3 offset = walker_.feet + rise - transition.center;
    const Vec3& direction = transition.direction;

    // Hinter einer geschlossenen Tür löst nichts aus. Ohne Türmodell gilt die Tür als offen.
    const float opened = transition.door.empty() ? 1.0F : doors_.openness(transition.door);
    if (opened <= 0.0F) {
        return Contact::None;
    }

    if (transition.isBox) {
        const bool inside = std::abs(offset.x) <= transition.half.x && std::abs(offset.y) <= transition.half.y &&
                            std::abs(offset.z) <= transition.half.z;
        return inside && core::dot(walker_.feet - before, direction) > 0.0F ? Contact::Crossed : Contact::None;
    }

    const float along = core::dot(offset, direction);
    const Vec3 sideways = offset - direction * along;
    const float aside = std::hypot(sideways.x, sideways.z);
    if (aside > kDoorHalfWidth || std::abs(offset.y) > kDoorHalfHeight) {
        return Contact::None;
    }
    const float previous = core::dot(before + rise - transition.center, direction);
    if (previous <= kDoorMargin && along > kDoorMargin && along < kDoorDepth) {
        return Contact::Crossed;
    }
    // Kommt die Figur trotz Drücken kaum voran, steht eine Wand in der Türöffnung.
    const float wanted = core::dot(intended, direction);
    const bool stuck = wanted > 0.0F && core::dot(walker_.feet - before, direction) < wanted * 0.25F;
    return stuck && opened >= 1.0F && along > -kDoorReach && along <= kDoorMargin && aside <= kPushHalfWidth ? Contact::Blocked
                                                                                          : Contact::None;
}

void Explorer::follow(const Transition& transition, Contact contact) {
    const auto* target = collisionOf(transition.to);
    if (!target) {
        return;
    }
    // Nahtlos weiterlaufen, wenn das Ziel an derselben Stelle Boden hat ...
    if (contact == Contact::Crossed) {
        const Vec3 probe = walker_.feet + Vec3{0.0F, kSeamless, 0.0F};
        if (const auto floor = target->floorBelow(probe, kSeamless * 2.0F)) {
            level_ = transition.to;
            if (walker_.grounded || *floor > walker_.feet.y) {
                walker_.feet.y = *floor;
            }
            return;
        }
    }
    // ... sonst wie das Spiel am PLAY-Punkt des Gegenstücks neu aufsetzen.
    place(transition.to, transition.arrival + Vec3{0.0F, kArrivalSearch, 0.0F});
}

bool Explorer::useChest(Vec3 facing) {
    std::optional<std::size_t> best;
    float nearest = kChestReach;
    for (std::size_t i = 0; i < decor_.size(); ++i) {
        if (decor_[i].kind != DecorKind::ChestLid || decor_[i].level != level_) {
            continue;
        }
        const Vec3 towards = decor_[i].pivot - walker_.feet;
        const float distance = std::hypot(towards.x, towards.z);
        if (distance <= nearest && towards.x * facing.x + towards.z * facing.z > 0.0F) {
            nearest = distance;
            best = i;
        }
    }
    if (!best) {
        return false;
    }
    activeChest_ = *best;
    lid_[*best].opening = !lid_[*best].opening;
    return true;
}

std::vector<float> Explorer::decorAngles(int level, float seconds) const {
    std::vector<float> angles;
    for (std::size_t i = 0; i < decor_.size(); ++i) {
        if (decor_[i].level == level) {
            angles.push_back(decorAngle(decor_[i], seconds, lid_[i].open));
        }
    }
    return angles;
}

void Explorer::update(Vec3 velocity, bool jump, float seconds) {
    dropCooldown_ = std::max(0.0F, dropCooldown_ - seconds);
    const auto* collision = collisionOf(level_);
    if (!collision || post_) {  // an der Stange bewegt nur climb()
        return;
    }
    const Vec3 before = walker_.feet;
    doors_.update(seconds, walker_.feet, settings_);
    const auto panels = doors_.panels();
    movables_.update(seconds, level_, walker_.feet, velocity, settings_);
    const auto boxes = movables_.boxes(level_);
    balls_.update(seconds, level_, *collision, walker_.feet, velocity, settings_);
    for (auto& lid : lid_) {
        lid.open = std::clamp(lid.open + (lid.opening ? 1.0F : -1.0F) * seconds / kLidSeconds, 0.0F, 1.0F);
    }
    if (knockSeconds_ > 0.0F) {
        knockSeconds_ -= seconds;
        velocity = knock_;
        jump = false;
    }
    moveWalker(walker_, *collision, velocity, jump, seconds, settings_, panels, boxes);
    updateRace(seconds);
    updateMotion(seconds);

    for (const auto& transition : transitions_) {
        if (transition.from != level_) {
            continue;
        }
        if (const auto touched = contact(transition, before, velocity * seconds); touched != Contact::None) {
            follow(transition, touched);
            return;
        }
    }
    collectPickups();
    if (walker_.grounded) {
        lastSafe_ = walker_.feet;
    } else if (walker_.feet.y < lowest_ - 2000.0F) {
        walker_ = {lastSafe_, 0.0F, true};
    }
}

}  // namespace garfield::world

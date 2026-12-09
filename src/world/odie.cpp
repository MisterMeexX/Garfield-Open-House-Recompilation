#include "world/odie.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace garfield::world {
namespace {

using core::Vec3;

// Geschwindigkeiten des Programms in Einheiten je Millisekunde (Garfields Gehen ist 3).
constexpr float kRunSpeed = 10.0F;  // Feld SPEED der Level mit Odie
constexpr float kFollowSpeed = 4.0F;
constexpr float kKickSpeed = 2.0F;
constexpr float kPerSecond = 1000.0F;

constexpr float kLeaveDistance = 1500.0F;  // so nah an der Figur hört er auf zu laufen
constexpr float kFollowDistance = 150.0F;  // so nah gibt er das Folgen auf
constexpr float kTurnDegrees = 4.0F;       // je Bild
constexpr int kKickFrames = 30;
constexpr int kKickCooldown = 500;
constexpr int kBumpCooldown = 150;  // eigene Zugabe: sonst rempelte er im Folgen ständig
constexpr float kBumpDistance = 550.0F;  // Radius beider Figuren zusammen
constexpr float kKickReach = 900.0F;
constexpr float kKickCone = 0.5F;  // Kosinus, wie beim Tritt der Figur (0x35FEC0)
constexpr float kFallBelow = 12000.0F;

WalkerSettings settings() {
    WalkerSettings result;
    result.height = 700.0F;
    return result;
}

std::uint32_t next(Odie& odie) {
    odie.seed ^= odie.seed << 13;
    odie.seed ^= odie.seed >> 17;
    odie.seed ^= odie.seed << 5;
    return odie.seed >> 4;
}

Vec3 forward(const Odie& odie) {
    const float radians = odie.creature.yawDegrees * std::numbers::pi_v<float> / 180.0F;
    return {std::sin(radians), 0.0F, std::cos(radians)};
}

float yawOf(Vec3 direction) { return std::atan2(direction.x, direction.z) * 180.0F / std::numbers::pi_v<float>; }

void startTurning(Odie& odie) {
    odie.state = OdieState::Turning;
    odie.frames = static_cast<int>(next(odie) % 110 + 120) / 4;
    odie.turnSign = next(odie) % 2 == 0 ? 1 : -1;
}

// Ein Bild des Originals. Rückgabe: angerempelt.
bool tick(Odie& odie, const CollisionWorld& world, const Vec3& player, std::span<const Panel> panels, bool tamed) {
    const Vec3 toPlayer{player.x - odie.walker.feet.x, 0.0F, player.z - odie.walker.feet.z};
    const float distance = std::hypot(toPlayer.x, toPlayer.z);
    odie.cooldown = std::max(0, odie.cooldown - 1);
    const float followStop = tamed ? kBumpDistance + 150.0F : kFollowDistance;

    Vec3 velocity{};
    bool moving = true;
    switch (odie.state) {
    case OdieState::Idle:
        moving = false;
        if (next(odie) % 100 == 0) {
            startTurning(odie);
        } else if (distance >= followStop && odie.cooldown == 0) {
            const auto roll = next(odie) % 1000;
            odie.state = roll == 0 || roll == 2 ? OdieState::Running
                         : roll == 1            ? OdieState::Walking
                                                : OdieState::Following;
        }
        break;
    case OdieState::Walking:
    case OdieState::Running:
        if (distance < kLeaveDistance) {
            odie.state = OdieState::Idle;
            moving = false;
        } else {
            velocity = forward(odie) * (kRunSpeed * kPerSecond);
        }
        break;
    case OdieState::Following:
        if (distance < followStop) {
            odie.state = OdieState::Idle;
            moving = false;
        } else {
            odie.creature.yawDegrees = yawOf(toPlayer);
            velocity = forward(odie) * (kFollowSpeed * kPerSecond);
        }
        break;
    case OdieState::Turning:
        odie.creature.yawDegrees += kTurnDegrees * static_cast<float>(odie.turnSign);
        velocity = forward(odie) * (kRunSpeed * 0.5F * kPerSecond);
        if (--odie.frames <= 0) {
            odie.state = OdieState::Idle;
        }
        break;
    case OdieState::Kicked:
        velocity = odie.away * (kKickSpeed * kPerSecond);
        if (--odie.frames <= 0) {
            odie.state = OdieState::Idle;
            odie.cooldown = kKickCooldown;
        }
        break;
    }

    if (moving) {
        const Vec3 before = odie.walker.feet;
        moveWalker(odie.walker, world, velocity, false, kOdieFrame, settings(), panels);
        const Vec3 moved = odie.walker.feet - before;
        const float wanted = std::hypot(velocity.x, velocity.z) * kOdieFrame;
        // Eine Wand im Weg: umdrehen (Zustand 7).
        if (odie.state != OdieState::Turning && odie.state != OdieState::Kicked &&
            std::hypot(moved.x, moved.z) < wanted * 0.25F) {
            startTurning(odie);
        }
    } else {
        moveWalker(odie.walker, world, {}, false, kOdieFrame, settings(), panels);
    }
    if (odie.walker.feet.y < odie.home.y - kFallBelow) {
        odie.walker = {odie.home, 0.0F, true};
    }
    odie.creature.position = odie.walker.feet;

    const float height = std::abs(player.y - odie.walker.feet.y);
    if (!tamed && odie.state == OdieState::Following && distance < kBumpDistance && height < settings().height) {
        odie.state = OdieState::Idle;
        odie.cooldown = kBumpCooldown;
        return true;
    }
    return false;
}

}  // namespace

bool placeOdie(Odie& odie, const CollisionWorld& world, Vec3 start, std::uint32_t seed) {
    const auto floor = world.floorBelow(start, 1.0e6F);
    if (!floor) {
        return false;
    }
    odie.home = {start.x, *floor, start.z};
    odie.walker = {odie.home, 0.0F, true};
    odie.creature.position = odie.home;
    odie.seed = seed * 2654435761U + 1U;
    return true;
}

bool updateOdie(Odie& odie, const CollisionWorld& world, const Vec3* player, std::span<const Panel> panels,
                float seconds, bool tamed) {
    if (!player) {
        odie.carry = 0.0F;
        return false;
    }
    odie.carry += seconds;
    bool bumped = false;
    while (odie.carry >= kOdieFrame) {
        odie.carry -= kOdieFrame;
        bumped = tick(odie, world, *player, panels, tamed) || bumped;
    }
    return bumped;
}

bool kickOdie(Odie& odie, Vec3 feet, Vec3 facing) {
    const Vec3 offset{odie.walker.feet.x - feet.x, 0.0F, odie.walker.feet.z - feet.z};
    const float distance = std::hypot(offset.x, offset.z);
    const float aim = std::hypot(facing.x, facing.z);
    if (odie.state == OdieState::Kicked || distance > kKickReach || distance < 1.0F || aim < 1.0e-3F ||
        (offset.x * facing.x + offset.z * facing.z) / (distance * aim) <= kKickCone) {
        return false;
    }
    odie.state = OdieState::Kicked;
    odie.frames = kKickFrames;
    odie.away = {offset.x / distance, 0.0F, offset.z / distance};
    odie.creature.yawDegrees = yawOf(odie.away);
    return true;
}

}  // namespace garfield::world
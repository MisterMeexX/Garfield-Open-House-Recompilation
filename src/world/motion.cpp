#include "world/motion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace garfield::world {
namespace {

using core::Vec3;

constexpr std::array<float, 3> kWindupTurn{0.8F, 2.0F, 1.1F};  // Bogenmaß pro Sekunde
constexpr float kWindupRadius = 450.0F;

constexpr float kPatrolRadius = 600.0F;
constexpr float kPatrolTurn = 0.7F;
constexpr float kSpiderSpeed = 900.0F;
constexpr float kNotice = 2200.0F;   // so nah wird die Figur bemerkt
constexpr float kLeash = 2000.0F;    // so weit entfernt sich eine Spinne von ihrem Platz
constexpr float kSameFloor = 700.0F;
constexpr float kBob = 0.6F;         // Pendeln am Faden, Bogenmaß pro Sekunde
constexpr float kBodyRadius = 450.0F;

}  // namespace

Vec3 windupOffset(int type, std::size_t phase, float seconds) {
    const float turn = kWindupTurn[static_cast<std::size_t>(std::clamp(type, 0, 2))];
    const float start = static_cast<float>(phase) * 1.7F;
    const float angle = start + seconds * turn;
    return {kWindupRadius * (std::cos(angle) - std::cos(start)), 0.0F,
            kWindupRadius * (std::sin(angle) - std::sin(start))};
}

void moveSpider(Spider& spider, const Vec3* prey, std::size_t phase, float seconds, float elapsed) {
    auto& creature = spider.creature;
    if (spider.stunSeconds > 0.0F) {
        spider.stunSeconds = std::max(0.0F, spider.stunSeconds - seconds);
        if (creature.web <= 0.0F) {
            creature.position.x += spider.knock.x * seconds;
            creature.position.z += spider.knock.z * seconds;
            const float damp = std::max(0.0F, 1.0F - 3.0F * seconds);
            spider.knock.x *= damp;
            spider.knock.z *= damp;
        }
        return;
    }
    if (creature.web > 0.0F) {
        const float angle = elapsed * kBob + static_cast<float>(phase);
        creature.position.y = spider.home.y + creature.web * 0.5F * (1.0F + std::cos(angle));
        return;
    }
    const float angle = elapsed * kPatrolTurn + static_cast<float>(phase) * 2.0F;
    Vec3 target = spider.home + Vec3{std::cos(angle) * kPatrolRadius, 0.0F, std::sin(angle) * kPatrolRadius};
    if (prey && std::abs(prey->y - spider.home.y) < kSameFloor &&
        std::hypot(prey->x - creature.position.x, prey->z - creature.position.z) < kNotice &&
        std::hypot(prey->x - spider.home.x, prey->z - spider.home.z) < kLeash) {
        target = {prey->x, spider.home.y, prey->z};
    }
    const Vec3 way = target - creature.position;
    const float distance = std::hypot(way.x, way.z);
    if (distance < 1.0F) {
        return;
    }
    const float step = std::min(distance, kSpiderSpeed * seconds);
    creature.position.x += way.x / distance * step;
    creature.position.z += way.z / distance * step;
    creature.yawDegrees = std::atan2(way.x, way.z) * 180.0F / std::numbers::pi_v<float>;
}

bool spiderTouches(const Spider& spider, Vec3 feet, float height) {
    const Vec3 offset = spider.creature.position - feet;
    return !spider.gone && spider.stunSeconds <= 0.0F && std::hypot(offset.x, offset.z) < kBodyRadius &&
           offset.y > -kBodyRadius && offset.y < height;
}

bool kickSpider(Spider& spider, Vec3 feet, Vec3 facing) {
    if (spider.gone || spider.stunSeconds > 0.0F) {
        return false;
    }
    const Vec3 offset = spider.creature.position - feet;
    const float dist = std::hypot(offset.x, offset.z);
    if (dist > 1100.0F || std::abs(offset.y) > 1000.0F) {
        return false;
    }
    const float fLen = std::hypot(facing.x, facing.z);
    if (fLen <= 0.0F) {
        return false;
    }
    const Vec3 dir = dist > 1.0F ? Vec3{offset.x / dist, 0.0F, offset.z / dist}
                                 : Vec3{facing.x / fLen, 0.0F, facing.z / fLen};
    const float dot = (dir.x * facing.x + dir.z * facing.z) / fLen;
    if (dot < 0.35F) {
        return false;
    }
    spider.stunSeconds = 3.0F;
    spider.knock = dir * 1200.0F;
    return true;
}

}  // namespace garfield::world

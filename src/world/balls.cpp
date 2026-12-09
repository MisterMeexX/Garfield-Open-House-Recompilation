#include "world/balls.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/text.h"

namespace garfield::world {
namespace {

using core::Vec3;

constexpr float kGravity = 9000.0F;
constexpr float kRollFriction = 1.1F;  // je Sekunde
constexpr float kBounce = 0.55F;
constexpr float kKick = 1.25F;         // Der Ball wird schneller als die Figur.
constexpr float kMinKick = 900.0F;
constexpr float kMaxSpeed = 6000.0F;
constexpr float kMinBounce = 400.0F;

float length(Vec3 v) { return std::sqrt(core::dot(v, v)); }

}  // namespace

std::vector<BallCopy> findBalls(const Level& level) {
    std::vector<BallCopy> balls;
    for (std::size_t i = 0; i < level.instanceCount(); ++i) {
        const auto placement = level.placement(level.instance(i).object);
        if (placement.type != "AI_BALL") {
            continue;
        }
        constexpr float huge = std::numeric_limits<float>::max();
        Vec3 low{huge, huge, huge};
        Vec3 high{-huge, -huge, -huge};
        for (const auto& triangle : level.instanceTriangles(i)) {
            for (const auto& v : triangle.vertices) {
                low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
                high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
            }
        }
        if (low.x > high.x) {
            continue;
        }
        BallCopy ball;
        ball.name = placement.name;
        ball.level = level.descriptor().id;
        ball.instance = i;
        ball.center = (low + high) * 0.5F;
        ball.radius = (high.y - low.y) * 0.5F;
        ball.mass = placement.source->number("MASS").value_or(1.0F);
        balls.push_back(std::move(ball));
    }
    return balls;
}

BallSet::BallSet(std::vector<BallCopy> copies) : copies_(std::move(copies)) {
    for (const auto& copy : copies_) {
        states_.push_back({copy.center, {}});
    }
}

Vec3 BallSet::offset(std::size_t copy) const { return states_.at(copy).position - copies_.at(copy).center; }

void BallSet::update(float seconds, int level, const CollisionWorld& world, Vec3 feet, Vec3 velocity,
                     const WalkerSettings& settings) {
    // Kleine Schritte, damit ein schneller Ball nicht durch Wände fliegt.
    const int steps = std::max(1, static_cast<int>(std::ceil(seconds / 0.01F)));
    const float dt = seconds / static_cast<float>(steps);
    for (std::size_t i = 0; i < copies_.size(); ++i) {
        if (copies_[i].level != level) {
            continue;
        }
        auto& ball = states_[i];
        const float radius = copies_[i].radius;
        for (int step = 0; step < steps; ++step) {
            // Anstoßen: Die Figur läuft gegen den Ball, und beide überlappen sich waagerecht und in der Höhe.
            const Vec3 apart{ball.position.x - feet.x, 0.0F, ball.position.z - feet.z};
            const float distance = std::hypot(apart.x, apart.z);
            const float speed = std::hypot(velocity.x, velocity.z);
            if (distance < radius + settings.radius && distance > 1.0F && feet.y < ball.position.y + radius &&
                feet.y + settings.height > ball.position.y - radius) {
                const Vec3 direction{apart.x / distance, 0.0F, apart.z / distance};
                const float approach = velocity.x * direction.x + velocity.z * direction.z;
                if (approach > 0.0F) {
                    const float push = std::max(kMinKick, speed * kKick);
                    ball.velocity.x = direction.x * push;
                    ball.velocity.z = direction.z * push;
                }
                // Nicht in der Figur stecken bleiben.
                const float overlap = radius + settings.radius - distance;
                ball.position = ball.position + direction * overlap;
            }

            ball.velocity.y -= kGravity * dt;
            ball.position = ball.position + ball.velocity * dt;

            if (const auto floor = world.floorBelow({ball.position.x, ball.position.y + radius, ball.position.z},
                                                    radius * 4.0F);
                floor && ball.position.y - radius <= *floor) {
                ball.position.y = *floor + radius;
                if (ball.velocity.y < -kMinBounce) {
                    ball.velocity.y = -ball.velocity.y * kBounce;
                } else {
                    ball.velocity.y = 0.0F;
                }
                const float keep = std::max(0.0F, 1.0F - kRollFriction * dt);
                ball.velocity.x *= keep;
                ball.velocity.z *= keep;
            }

            const Vec3 push = world.wallPush({ball.position.x, ball.position.y - radius * 0.5F, ball.position.z},
                                             ball.position.y + radius * 0.8F, radius);
            if (const float amount = length(push); amount > 0.0F) {
                ball.position = ball.position + push;
                const Vec3 normal = push * (1.0F / amount);
                const float into = core::dot(ball.velocity, normal);
                if (into < 0.0F) {
                    ball.velocity = ball.velocity - normal * (into * (1.0F + kBounce));
                }
            }
            const float total = length(ball.velocity);
            if (total > kMaxSpeed) {
                ball.velocity = ball.velocity * (kMaxSpeed / total);
            }
        }
    }
}

}  // namespace garfield::world
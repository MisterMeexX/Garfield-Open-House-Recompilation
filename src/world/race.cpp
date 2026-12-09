#include "world/race.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace garfield::world {
namespace {

using core::Vec3;

constexpr int kMarks = 30;
constexpr std::array<int, Race::kGates> kGateMarks{3, 9, 15, 21, 27, 0};
constexpr int kStepsPerLap = 60;
constexpr int kFinalStep = Race::kLaps * kStepsPerLap + 1;
constexpr float kSlowest = 3500.0F;
constexpr float kFastest = 3850.0F;
constexpr float kSideways = 300.0F;
constexpr float kGateHeight = 2000.0F;

}  // namespace

Vec3 splinePoint(std::span<const Vec3> points, float t) {
    const auto count = points.size();
    const float scaled = (t - std::floor(t)) * static_cast<float>(count);
    const auto segment = static_cast<std::size_t>(scaled) % count;
    const float u = scaled - std::floor(scaled);
    const float u2 = u * u;
    const float u3 = u2 * u;
    const std::array<float, 4> weights{(1.0F - 3.0F * u + 3.0F * u2 - u3) / 6.0F,
                                       (4.0F - 6.0F * u2 + 3.0F * u3) / 6.0F,
                                       (1.0F + 3.0F * u + 3.0F * u2 - 3.0F * u3) / 6.0F, u3 / 6.0F};
    Vec3 result;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        result = result + points[(segment + i) % count] * weights[i];
    }
    return result;
}

Race::Race(std::vector<Vec3> track, std::uint32_t seed) : track_(std::move(track)), seed_(seed | 1U) {
    for (auto& rival : rivals_) {
        rival.position = splinePoint(track_, 0.0F);
        rival.speed = kSlowest + (kFastest - kSlowest) * random();
        aim(rival);
    }
}

float Race::random() {
    // Kleiner Xorshift: gleiche Saat, gleiches Rennen.
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(seed_ % 10001U) / 10000.0F;
}

void Race::aim(Rival& rival) {
    ++rival.steps;
    const float t = static_cast<float>(rival.steps % kStepsPerLap) / static_cast<float>(kStepsPerLap);
    Vec3 target = splinePoint(track_, t);
    const Vec3 along = target - rival.position;
    const float length = std::hypot(along.x, along.z);
    if (length > 1.0F) {
        const float side = kSideways * (random() * 2.0F - 1.0F);
        target = target + Vec3{along.z / length * side, 0.0F, -along.x / length * side};
        rival.yawDegrees = std::atan2(along.x, along.z) * 180.0F / std::numbers::pi_v<float>;
    }
    rival.target = target;
}

Vec3 Race::gate(int index) const {
    const int mark = kGateMarks[static_cast<std::size_t>(std::clamp(index, 0, kGates - 1))];
    return splinePoint(track_, static_cast<float>(mark) / static_cast<float>(kMarks));
}

void Race::update(Vec3 player, float seconds) {
    if (state_ == State::Countdown) {
        countdown_ -= seconds;
        if (countdown_ > 0.0F) {
            return;
        }
        seconds = -countdown_;
        countdown_ = 0.0F;
        state_ = State::Running;
    }
    if (state_ != State::Running) {
        return;
    }
    const Vec3 offset = player - gate(next_);
    if (std::hypot(offset.x, offset.z) <= kGateRadius && std::abs(offset.y) <= kGateHeight) {
        if (++next_ == kGates) {
            next_ = 0;
            if (++lap_ == kLaps) {
                state_ = State::Won;
                return;
            }
        }
    }
    for (auto& rival : rivals_) {
        float way = rival.speed * seconds;
        while (way > 0.0F && rival.steps < kFinalStep) {
            const Vec3 rest = rival.target - rival.position;
            const float distance = std::sqrt(core::dot(rest, rest));
            if (distance > way) {
                rival.position = rival.position + rest * (way / distance);
                break;
            }
            way -= distance;
            rival.position = rival.target;
            aim(rival);
        }
        if (rival.steps >= kFinalStep) {
            state_ = State::Lost;
        }
    }
}

}  // namespace garfield::world

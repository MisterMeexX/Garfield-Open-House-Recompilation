#include "world/figure_animator.h"

#include <cmath>

namespace garfield::world {
namespace {

constexpr float kMovingSpeed = 200.0F;
constexpr float kRunningSpeed = 4500.0F;
constexpr float kFallDelay = 0.12F;  // kurze Lücken auf Treppen sind noch kein Sprung

}  // namespace

Clip FigureAnimator::choose(const FigureState& state) {
    if (state.climbing) {
        door_ = false;
        return state.climbDirection > 0.0F   ? Clip::ClimbUp
               : state.climbDirection < 0.0F ? Clip::ClimbDown
                                             : Clip::ClimbIdle;
    }
    if (airborne_ >= kFallDelay) {
        door_ = false;
        return Clip::Jump;
    }
    if (state.speed >= kMovingSpeed) {
        door_ = false;
        return state.speed >= kRunningSpeed ? Clip::Run : Clip::Walk;
    }
    return door_ ? Clip::Door : Clip::Idle;
}

void FigureAnimator::update(const FigureState& state, float seconds) {
    airborne_ = state.grounded || state.climbing ? 0.0F : airborne_ + seconds;
    const Clip next = choose(state);
    time_ = next == clip_ ? time_ + seconds : 0.0F;
    clip_ = next;

    const float duration = durations_[static_cast<std::size_t>(clip_)];
    if (duration <= 0.0F) {
        time_ = 0.0F;
    } else if (clip_ == Clip::Jump) {
        time_ = std::fmin(time_, duration);  // bleibt in der letzten Haltung
    } else if (clip_ == Clip::Door && time_ >= duration) {
        door_ = false;
        clip_ = Clip::Idle;
        time_ = 0.0F;
    } else {
        time_ = std::fmod(time_, duration);
    }
}

}  // namespace garfield::world

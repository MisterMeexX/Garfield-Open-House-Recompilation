#include "game/controls.h"

#include <algorithm>
#include <cmath>

namespace garfield::game {
namespace {

constexpr float kDeadZone = 0.22F;
constexpr float kRunDeflection = 0.92F;  // Stick ganz ausgelenkt heißt rennen
constexpr float kMenuDeflection = 0.6F;
constexpr float kRepeatDelay = 0.4F;
constexpr float kRepeatInterval = 0.12F;

// Runde Totzone; dahinter wächst der Ausschlag wieder bei 0 beginnend.
void applyDeadZone(float& x, float& y) {
    const float length = std::hypot(x, y);
    if (length <= kDeadZone) {
        x = y = 0.0F;
        return;
    }
    const float scaled = std::min((length - kDeadZone) / (1.0F - kDeadZone), 1.0F);
    x *= scaled / length;
    y *= scaled / length;
}

float stronger(float a, float b) { return std::abs(a) >= std::abs(b) ? a : b; }

}  // namespace

ControlState merge(const ControlState& a, const ControlState& b) {
    ControlState result;
    result.moveX = stronger(a.moveX, b.moveX);
    result.moveY = stronger(a.moveY, b.moveY);
    result.lookX = stronger(a.lookX, b.lookX);
    result.lookY = stronger(a.lookY, b.lookY);
    result.run = a.run || b.run;
    result.actions = a.actions | b.actions;
    return result;
}

ControlState fromPad(const PadState& state) {
    ControlState result;
    result.moveX = state.leftX;
    result.moveY = state.leftY;
    result.lookX = state.rightX;
    result.lookY = state.rightY;
    applyDeadZone(result.moveX, result.moveY);
    applyDeadZone(result.lookX, result.lookY);
    const auto down = [&state](std::uint32_t mask) { return (state.buttons & mask) != 0; };
    const auto map = [&](std::uint32_t mask, Action action) {
        if (down(mask)) {
            result.press(action);
        }
    };
    result.run = down(pad::kLeftShoulder | pad::kLeftTrigger) ||
                 std::hypot(result.moveX, result.moveY) >= kRunDeflection;
    map(pad::kSouth, Action::Jump);
    map(pad::kSouth, Action::Accept);
    map(pad::kEast, Action::Back);
    map(pad::kEast | pad::kRightShoulder | pad::kRightTrigger, Action::Vacuum);
    map(pad::kWest, Action::Use);
    map(pad::kNorth, Action::View);
    map(pad::kStart, Action::Pause);
    map(pad::kSelect, Action::Tasks);
    map(pad::kUp, Action::Up);
    map(pad::kDown, Action::Down);
    map(pad::kDown, Action::Drop);
    map(pad::kLeft, Action::Left);
    map(pad::kRight, Action::Right);
    map(pad::kLeft | pad::kRight, Action::CycleSlot);
    // Auch der linke Stick blättert in Menüs.
    if (state.leftY > kMenuDeflection) {
        result.press(Action::Up);
    } else if (state.leftY < -kMenuDeflection) {
        result.press(Action::Down);
    }
    if (state.leftX < -kMenuDeflection) {
        result.press(Action::Left);
    } else if (state.leftX > kMenuDeflection) {
        result.press(Action::Right);
    }
    return result;
}

PadState fromJoystick(std::uint32_t buttons, const std::array<float, 4>& axes, float povDegrees, bool sony) {
    // Bit n des Joysticks -> Lage der Taste.
    static constexpr std::array<std::uint32_t, 10> kSony{
        pad::kWest,        pad::kSouth,         pad::kEast,   pad::kNorth, pad::kLeftShoulder,
        pad::kRightShoulder, pad::kLeftTrigger, pad::kRightTrigger, pad::kSelect, pad::kStart};
    static constexpr std::array<std::uint32_t, 10> kPlain{
        pad::kSouth,       pad::kEast,          pad::kWest,        pad::kNorth,         pad::kLeftShoulder,
        pad::kRightShoulder, pad::kSelect,      pad::kStart,       pad::kLeftTrigger,   pad::kRightTrigger};
    const auto& layout = sony ? kSony : kPlain;
    PadState state;
    for (std::size_t bit = 0; bit < layout.size(); ++bit) {
        if (buttons & (1U << bit)) {
            state.buttons |= layout[bit];
        }
    }
    state.leftX = axes[0];
    state.leftY = -axes[1];
    state.rightX = axes[2];
    state.rightY = -axes[3];
    if (povDegrees >= 0.0F) {
        if (povDegrees >= 315.0F || povDegrees <= 45.0F) {
            state.buttons |= pad::kUp;
        }
        if (povDegrees >= 45.0F && povDegrees <= 135.0F) {
            state.buttons |= pad::kRight;
        }
        if (povDegrees >= 135.0F && povDegrees <= 225.0F) {
            state.buttons |= pad::kDown;
        }
        if (povDegrees >= 225.0F && povDegrees <= 315.0F) {
            state.buttons |= pad::kLeft;
        }
    }
    return state;
}

void Tracker::update(const ControlState& state, float seconds) {
    for (std::size_t i = 0; i < kCount; ++i) {
        const auto action = static_cast<Action>(i);
        const bool now = state.has(action);
        const bool before = state_.has(action);
        pressed_[i] = now && !before;
        if (!now) {
            blocked_[i] = false;
            heldSeconds_[i] = 0.0F;
            continue;
        }
        const bool repeats = action == Action::Up || action == Action::Down || action == Action::Left ||
                             action == Action::Right;
        if (repeats && before && !blocked_[i]) {
            heldSeconds_[i] += seconds;
            if (heldSeconds_[i] >= kRepeatDelay) {
                heldSeconds_[i] -= kRepeatInterval;
                pressed_[i] = true;
            }
        }
    }
    state_ = state;
}

void Tracker::consume() {
    for (std::size_t i = 0; i < kCount; ++i) {
        blocked_[i] = state_.has(static_cast<Action>(i));
        pressed_[i] = false;
    }
}

}  // namespace garfield::game

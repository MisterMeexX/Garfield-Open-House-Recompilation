#include "input.h"

#include <mmsystem.h>
#include <xinput.h>

#include <algorithm>
#include <array>

namespace garfield::app {
namespace {

constexpr float kSearchInterval = 2.0F;  // Suchen nach neuen Geräten ist teuer
constexpr WORD kSonyVendor = 0x054C;
constexpr BYTE kTriggerThreshold = 60;

bool keyDown(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

float axis(bool positive, bool negative) { return (positive ? 1.0F : 0.0F) - (negative ? 1.0F : 0.0F); }

game::ControlState keyboard() {
    using game::Action;
    game::ControlState state;
    state.moveY = axis(keyDown('W'), keyDown('S'));
    state.moveX = axis(keyDown('D'), keyDown('A'));
    state.lookX = axis(keyDown(VK_RIGHT), keyDown(VK_LEFT));
    state.lookY = axis(keyDown(VK_PRIOR), keyDown(VK_NEXT));
    state.run = keyDown(VK_SHIFT);
    const auto map = [&state](bool down, Action action) {
        if (down) {
            state.press(action);
        }
    };
    map(keyDown(VK_SPACE), Action::Jump);
    map(keyDown('E'), Action::Use);
    map(keyDown('F') || keyDown(VK_LBUTTON), Action::Vacuum);
    map(keyDown('G') || keyDown(VK_BACK), Action::Drop);
    map(keyDown('Q'), Action::CycleSlot);
    map(keyDown('T'), Action::View);
    map(keyDown(VK_ESCAPE), Action::Pause);
    map(keyDown(VK_TAB), Action::Tasks);
    map(keyDown(VK_F5), Action::Save);
    map(keyDown(VK_F9), Action::Load);
    map(keyDown(VK_UP) || keyDown('W'), Action::Up);
    map(keyDown(VK_DOWN) || keyDown('S'), Action::Down);
    map(keyDown(VK_LEFT) || keyDown('A'), Action::Left);
    map(keyDown(VK_RIGHT) || keyDown('D'), Action::Right);
    map(keyDown(VK_RETURN) || keyDown(VK_SPACE) || keyDown('E'), Action::Accept);
    map(keyDown(VK_ESCAPE) || keyDown(VK_BACK), Action::Back);
    return state;
}

float stick(SHORT value) { return std::clamp(static_cast<float>(value) / 32767.0F, -1.0F, 1.0F); }

}  // namespace

POINT Input::takeMouseLook() {
    const POINT result{lookX_, lookY_};
    lookX_ = lookY_ = 0;
    return result;
}

bool Input::readXInput(game::PadState& state, float seconds) {
    XINPUT_STATE raw{};
    if (xinputUser_ < 0 || XInputGetState(static_cast<DWORD>(xinputUser_), &raw) != ERROR_SUCCESS) {
        xinputUser_ = -1;
        xinputSearch_ -= seconds;
        if (xinputSearch_ > 0.0F) {
            return false;
        }
        xinputSearch_ = kSearchInterval;
        for (DWORD user = 0; user < XUSER_MAX_COUNT && xinputUser_ < 0; ++user) {
            if (XInputGetState(user, &raw) == ERROR_SUCCESS) {
                xinputUser_ = static_cast<int>(user);
            }
        }
        if (xinputUser_ < 0) {
            return false;
        }
    }
    const auto& pad = raw.Gamepad;
    state.leftX = stick(pad.sThumbLX);
    state.leftY = stick(pad.sThumbLY);
    state.rightX = stick(pad.sThumbRX);
    state.rightY = stick(pad.sThumbRY);
    const auto map = [&state](bool down, std::uint32_t button) {
        if (down) {
            state.buttons |= button;
        }
    };
    const auto has = [&pad](WORD mask) { return (pad.wButtons & mask) != 0; };
    map(has(XINPUT_GAMEPAD_A), game::pad::kSouth);
    map(has(XINPUT_GAMEPAD_B), game::pad::kEast);
    map(has(XINPUT_GAMEPAD_X), game::pad::kWest);
    map(has(XINPUT_GAMEPAD_Y), game::pad::kNorth);
    map(has(XINPUT_GAMEPAD_LEFT_SHOULDER), game::pad::kLeftShoulder);
    map(has(XINPUT_GAMEPAD_RIGHT_SHOULDER), game::pad::kRightShoulder);
    map(pad.bLeftTrigger > kTriggerThreshold, game::pad::kLeftTrigger);
    map(pad.bRightTrigger > kTriggerThreshold, game::pad::kRightTrigger);
    map(has(XINPUT_GAMEPAD_BACK), game::pad::kSelect);
    map(has(XINPUT_GAMEPAD_START), game::pad::kStart);
    map(has(XINPUT_GAMEPAD_DPAD_UP), game::pad::kUp);
    map(has(XINPUT_GAMEPAD_DPAD_DOWN), game::pad::kDown);
    map(has(XINPUT_GAMEPAD_DPAD_LEFT), game::pad::kLeft);
    map(has(XINPUT_GAMEPAD_DPAD_RIGHT), game::pad::kRight);
    return true;
}

bool Input::readJoystick(game::PadState& state, float seconds) {
    JOYINFOEX raw{};
    raw.dwSize = sizeof(raw);
    raw.dwFlags = JOY_RETURNALL;
    if (joystick_ < 0 || joyGetPosEx(static_cast<UINT>(joystick_), &raw) != JOYERR_NOERROR) {
        joystick_ = -1;
        joystickSearch_ -= seconds;
        if (joystickSearch_ > 0.0F) {
            return false;
        }
        joystickSearch_ = kSearchInterval;
        for (UINT id = 0; id < joyGetNumDevs() && id < 16 && joystick_ < 0; ++id) {
            if (joyGetPosEx(id, &raw) == JOYERR_NOERROR) {
                joystick_ = static_cast<int>(id);
            }
        }
        if (joystick_ < 0) {
            return false;
        }
    }
    JOYCAPSW caps{};
    if (joyGetDevCapsW(static_cast<UINT_PTR>(joystick_), &caps, sizeof(caps)) != JOYERR_NOERROR) {
        return false;
    }
    joystickIsSony_ = caps.wMid == kSonyVendor;
    const auto normalized = [](DWORD value, UINT low, UINT high) {
        return high > low ? std::clamp((static_cast<float>(value) - static_cast<float>(low)) /
                                               static_cast<float>(high - low) * 2.0F -
                                           1.0F,
                                       -1.0F, 1.0F)
                          : 0.0F;
    };
    const std::array<float, 4> axes{normalized(raw.dwXpos, caps.wXmin, caps.wXmax),
                                    normalized(raw.dwYpos, caps.wYmin, caps.wYmax),
                                    normalized(raw.dwZpos, caps.wZmin, caps.wZmax),
                                    normalized(raw.dwRpos, caps.wRmin, caps.wRmax)};
    const float pov = raw.dwPOV == JOY_POVCENTERED ? -1.0F : static_cast<float>(raw.dwPOV) / 100.0F;
    state = game::fromJoystick(raw.dwButtons, axes, pov, joystickIsSony_);
    return true;
}

game::ControlState Input::poll(bool focused, float seconds) {
    if (!focused) {
        takeMouseLook();
        return {};
    }
    const auto keys = keyboard();
    game::PadState pad;
    // Die Joystick-Schnittstelle sieht auch XInput-Pads; deshalb nur, wenn XInput nichts hat.
    const bool connected = readXInput(pad, seconds) || readJoystick(pad, seconds);
    const auto padState = connected ? game::fromPad(pad) : game::ControlState{};
    if (padState.actions != 0 || padState.moveX != 0.0F || padState.moveY != 0.0F || padState.lookX != 0.0F) {
        usingPad_ = true;
    } else if (keys.actions != 0) {
        usingPad_ = false;
    }
    return game::merge(keys, padState);
}

}  // namespace garfield::app

#pragma once

// Liest Tastatur, Maus und Gamepads. Xbox-kompatible Pads laufen über XInput; PlayStation- und
// andere Pads, die XInput nicht kennt, über die Joystick-Schnittstelle von Windows.

#include <windows.h>

#include "game/controls.h"

namespace garfield::app {

class Input {
public:
    // Der Zustand aller Geräte jetzt. `focused` = false liefert Ruhe.
    game::ControlState poll(bool focused, float seconds);

    // Mausbewegung bei gedrückter rechter Taste, seit dem letzten Aufruf, in Pixeln.
    void mouseLook(int dx, int dy) {
        lookX_ += dx;
        lookY_ += dy;
    }
    POINT takeMouseLook();
    // War zuletzt ein Gamepad in Benutzung? Entscheidet über die angezeigte Hilfe.
    bool usingPad() const { return usingPad_; }

private:
    bool readXInput(game::PadState& state, float seconds);
    bool readJoystick(game::PadState& state, float seconds);

    long lookX_ = 0;
    long lookY_ = 0;
    int xinputUser_ = -1;
    int joystick_ = -1;
    bool joystickIsSony_ = false;
    float xinputSearch_ = 0.0F;  // Sekunden bis zur nächsten Suche
    float joystickSearch_ = 0.0F;
    bool usingPad_ = false;
};

}  // namespace garfield::app

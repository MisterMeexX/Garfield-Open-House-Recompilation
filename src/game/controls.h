#pragma once

// Eingaben unabhängig vom Gerät: Tastatur, XInput und Windows-Joysticks liefern alle einen
// ControlState; Tracker macht daraus Tastendrücke.

#include <array>
#include <cstddef>
#include <cstdint>

namespace garfield::game {

enum class Action {
    Jump,
    Use,
    Vacuum,
    View,
    Pause,
    Tasks,
    Save,
    Load,
    Up,
    Down,
    Left,
    Right,
    Accept,
    Back,
    Drop,
    CycleSlot,
    Count
};

struct ControlState {
    float moveX = 0.0F;  // -1 links bis 1 rechts
    float moveY = 0.0F;  // -1 zurück bis 1 vor
    float lookX = 0.0F;  // Kamera drehen, -1 bis 1
    float lookY = 0.0F;  // -1 nach unten bis 1 nach oben
    bool run = false;
    std::uint32_t actions = 0;

    void press(Action action) { actions |= 1U << static_cast<unsigned>(action); }
    bool has(Action action) const { return (actions & (1U << static_cast<unsigned>(action))) != 0; }
};

// Beide Quellen zusammen: stärkere Achse gewinnt, Tasten werden vereinigt.
ControlState merge(const ControlState& a, const ControlState& b);

// Tasten eines Gamepads, nach Lage benannt (South ist A bzw. Kreuz).
namespace pad {
inline constexpr std::uint32_t kSouth = 1U << 0;
inline constexpr std::uint32_t kEast = 1U << 1;
inline constexpr std::uint32_t kWest = 1U << 2;
inline constexpr std::uint32_t kNorth = 1U << 3;
inline constexpr std::uint32_t kLeftShoulder = 1U << 4;
inline constexpr std::uint32_t kRightShoulder = 1U << 5;
inline constexpr std::uint32_t kLeftTrigger = 1U << 6;
inline constexpr std::uint32_t kRightTrigger = 1U << 7;
inline constexpr std::uint32_t kSelect = 1U << 8;  // Back, View, Share
inline constexpr std::uint32_t kStart = 1U << 9;
inline constexpr std::uint32_t kUp = 1U << 10;
inline constexpr std::uint32_t kDown = 1U << 11;
inline constexpr std::uint32_t kLeft = 1U << 12;
inline constexpr std::uint32_t kRight = 1U << 13;
}  // namespace pad

struct PadState {
    float leftX = 0.0F;  // -1 bis 1, y nach oben
    float leftY = 0.0F;
    float rightX = 0.0F;
    float rightY = 0.0F;
    std::uint32_t buttons = 0;
};

// Belegung: South springen/bestätigen, East saugen/zurück, West benutzen, North Ansicht,
// RB/RT saugen, LB/LT rennen, Start Pause, Select Aufgabenliste.
ControlState fromPad(const PadState& state);

// Zustand eines Joysticks aus der Windows-Joystick-Schnittstelle. `axes` sind X, Y, Z, R in
// -1 bis 1 mit y nach unten, `povDegrees` ist negativ, wenn das Steuerkreuz ruht. `sony` wählt die
// Reihenfolge der PlayStation-Controller, sonst gilt die gängige A-B-X-Y-Reihenfolge.
PadState fromJoystick(std::uint32_t buttons, const std::array<float, 4>& axes, float povDegrees, bool sony);

// Tastendrücke aus dem gehaltenen Zustand. Richtungen wiederholen sich beim Halten.
class Tracker {
public:
    void update(const ControlState& state, float seconds);
    // Seit dem letzten update() neu gedrückt (oder Wiederholung).
    bool pressed(Action action) const { return pressed_[index(action)]; }
    bool held(Action action) const { return state_.has(action) && !blocked_[index(action)]; }
    const ControlState& state() const { return state_; }
    // Alles gerade Gehaltene zählt erst wieder nach dem Loslassen, etwa nach dem Schließen eines
    // Menüs mit derselben Taste, die im Spiel springt.
    void consume();

private:
    static constexpr std::size_t kCount = static_cast<std::size_t>(Action::Count);
    static std::size_t index(Action action) { return static_cast<std::size_t>(action); }

    ControlState state_;
    std::array<bool, kCount> pressed_{};
    std::array<bool, kCount> blocked_{};
    std::array<float, kCount> heldSeconds_{};
};

}  // namespace garfield::game

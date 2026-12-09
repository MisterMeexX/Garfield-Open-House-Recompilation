#pragma once

// Welche Bewegung die Figur gerade zeigt. Die Regeln sind selbst gewählt, nicht aus dem Spiel gelesen.

#include <array>
#include <cstddef>

namespace garfield::world {

enum class Clip { Idle, Walk, Run, Jump, ClimbIdle, ClimbUp, ClimbDown, Door };
inline constexpr std::size_t kClipCount = 8;

// Was die Figur in diesem Augenblick tut.
struct FigureState {
    bool climbing = false;
    float climbDirection = 0.0F;  // > 0 hoch, < 0 runter
    bool grounded = true;
    float speed = 0.0F;  // waagerecht, Einheiten pro Sekunde
};

class FigureAnimator {
public:
    explicit FigureAnimator(const std::array<float, kClipCount>& durations) : durations_(durations) {}

    // Spielt beim nächsten Stehen einmal das Öffnen einer Tür.
    void playDoor() { door_ = true; }
    void update(const FigureState& state, float seconds);

    Clip clip() const { return clip_; }
    float time() const { return time_; }  // Sekunden innerhalb der Bewegung

private:
    Clip choose(const FigureState& state);

    std::array<float, kClipCount> durations_;
    Clip clip_ = Clip::Idle;
    float time_ = 0.0F;
    float airborne_ = 0.0F;  // wie lange ohne Boden
    bool door_ = false;
};

}  // namespace garfield::world

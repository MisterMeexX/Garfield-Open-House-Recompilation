#pragma once

// Das Wettrennen gegen Nermal und Odie im Garten, nach dem Originalprogramm (Routinen ab 0x4062C0):
// 30 Wegmarken auf einem geschlossenen B-Spline; jede dritte ist abwechselnd Kontrollpunkt oder
// Hürde, die erste das Ziel. Die Figur muss die fünf Kontrollpunkte der Reihe nach und dann das
// Ziel durchlaufen, drei Runden lang. Die Gegner laufen die Bahn in 60 Schritten je Runde mit
// 3500 bis 3850 Einheiten pro Sekunde und bis zu 300 Einheiten Versatz zur Seite. Hürden und
// Hütchen bremsen hier nicht; der Countdown ist selbst gewählt.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/math.h"

namespace garfield::world {

// Punkt auf dem geschlossenen kubischen B-Spline; `t` von 0 bis 1 läuft einmal herum.
core::Vec3 splinePoint(std::span<const core::Vec3> points, float t);

class Race {
public:
    static constexpr int kLaps = 3;
    static constexpr int kGates = 6;  // fünf Kontrollpunkte und das Ziel
    static constexpr float kGateRadius = 1200.0F;
    static constexpr float kCountdown = 3.0F;

    enum class State { Countdown, Running, Won, Lost };

    struct Rival {
        core::Vec3 position;
        core::Vec3 target;
        float speed = 0.0F;
        float yawDegrees = 0.0F;
        int steps = 0;  // erreichte oder angesteuerte Bahnschritte
    };

    // `track` sind die Stützpunkte in Weltkoordinaten, mindestens vier.
    Race(std::vector<core::Vec3> track, std::uint32_t seed);

    void update(core::Vec3 player, float seconds);

    State state() const { return state_; }
    float countdown() const { return countdown_; }
    int lap() const { return lap_; }  // vollendete Runden
    int nextGate() const { return next_; }
    core::Vec3 gate(int index) const;  // 0 bis 4 Kontrollpunkte, 5 das Ziel
    const std::array<Rival, 2>& rivals() const { return rivals_; }

private:
    float random();  // 0 bis 1
    void aim(Rival& rival);

    std::vector<core::Vec3> track_;
    std::uint32_t seed_;
    std::array<Rival, 2> rivals_{};
    State state_ = State::Countdown;
    float countdown_ = kCountdown;
    int lap_ = 0;
    int next_ = 0;
};

}  // namespace garfield::world

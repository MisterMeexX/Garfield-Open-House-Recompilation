#pragma once

// Das Minispiel „Garfields Videospiel“ (Text 188: „cool! My own video game“). VIDGAME.PAK enthält dafür nur
// Modelle: 8 gläserne Würfel (block1 bis 8, Kantenlänge 50), zwei Asteroiden, drei Planeten mit Ring, ein
// Rahmen von 694 x 1018 Einheiten und eine Himmelskugel. Die Spielregeln selbst liegen im Programm in einem
// Objektsystem von rund einem Dutzend Klassen (0x37E4B0 bis 0x38A000), das dieser Nachbau nicht übernimmt.
// Gespielt wird deshalb ein eigenes Spiel aus diesen Teilen: Würfelmauer abräumen, Asteroid als Ball, Schläger
// unten. Stufen, Wertung (Texte 140 bis 156) und Highscore-Liste mit Namenseingabe folgen den Texten des Spiels.
//
// Dieses Modul kennt keine Grafik. Koordinaten: x nach rechts, y nach oben, Mitte des Spielfelds im Ursprung.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace garfield::game {

enum class ArcadeLevel { Easy, Normal, Hard };
inline constexpr std::size_t kArcadeLevels = 3;

inline constexpr float kFieldWidth = 650.0F;   // 13 Würfel
inline constexpr float kFieldHeight = 900.0F;
inline constexpr float kBrick = 50.0F;
inline constexpr float kBrickHeight = 25.0F;
inline constexpr float kBallRadius = 14.0F;
inline constexpr float kPaddleHeight = 20.0F;
inline constexpr float kPaddleY = -kFieldHeight / 2.0F + 60.0F;  // Mitte des Schlägers
inline constexpr int kArcadeLives = 3;

struct ArcadeBrick {
    float x = 0.0F;     // Mitte
    float y = 0.0F;
    int type = 1;       // 1 bis 8: Modell block<type> und Wertung
    int hits = 1;       // noch nötige Treffer
    bool alive = true;
};

enum class ArcadeEvent { PaddleHit, BrickHit, BrickBroken, WallHit, BallLost, BallServed, LevelCleared, GameOver };
enum class ArcadePhase { Serving, Playing, Cleared, Over };

struct ArcadeRules {
    int rows = 5;
    int toughRows = 0;      // so viele der oberen Reihen brauchen zwei Treffer
    float ballSpeed = 420.0F;
    float paddleWidth = 130.0F;
    float paddleSpeed = 620.0F;
};

ArcadeRules arcadeRules(ArcadeLevel level);

class ArcadeGame {
public:
    ArcadeGame(ArcadeLevel level, std::uint32_t seed);

    ArcadeLevel level() const { return level_; }
    ArcadePhase phase() const { return phase_; }
    int score() const { return score_; }
    int lives() const { return lives_; }
    float paddleX() const { return paddleX_; }
    float paddleWidth() const { return rules_.paddleWidth; }
    float ballX() const { return ballX_; }
    float ballY() const { return ballY_; }
    const std::vector<ArcadeBrick>& bricks() const { return bricks_; }
    std::size_t bricksLeft() const;
    float elapsed() const { return elapsed_; }

    // ``steer`` von -1 (links) bis 1 (rechts); ``launch`` schickt den Ball los. Rückgabe: Ereignisse seit dem Aufruf.
    std::vector<ArcadeEvent> update(float seconds, float steer, bool launch);

    // 0 = GOOD JOB! (Text 149), 1 = OUTSTANDING! (150), 2 = SUPERB! (151) nach geräumter Mauer, je nach
    // verbleibenden Leben; leer, solange nicht geräumt.
    std::optional<int> grade() const;

private:
    void resetBall();
    // Ein Schritt der Bewegung; ``events`` sammelt, was geschah.
    void step(float seconds, std::vector<ArcadeEvent>& events);
    bool hitBricks(std::vector<ArcadeEvent>& events);

    ArcadeLevel level_;
    ArcadeRules rules_;
    ArcadePhase phase_ = ArcadePhase::Serving;
    std::vector<ArcadeBrick> bricks_;
    int score_ = 0;
    int lives_ = kArcadeLives;
    float paddleX_ = 0.0F;
    float ballX_ = 0.0F;
    float ballY_ = 0.0F;
    float velocityX_ = 0.0F;
    float velocityY_ = 0.0F;
    float speed_ = 0.0F;
    float elapsed_ = 0.0F;
    std::uint32_t seed_;
};

// Höchstens fünf Einträge je Stufe, der beste zuerst.
inline constexpr std::size_t kArcadeScoresPerLevel = 5;
inline constexpr std::size_t kArcadeNameLength = 3;

struct ArcadeScore {
    std::string name;
    int score = 0;
};

class ArcadeScores {
public:
    const std::vector<ArcadeScore>& table(ArcadeLevel level) const { return tables_[static_cast<std::size_t>(level)]; }
    // Käme ``score`` in die Liste? Null Punkte nie.
    bool qualifies(ArcadeLevel level, int score) const;
    // Trägt ein; Rückgabe ist der Platz (0 = bester) oder nichts, wenn der Eintrag nicht in die Liste kommt.
    std::optional<std::size_t> add(ArcadeLevel level, std::string_view name, int score);

    std::string write() const;
    // Liest, was write() schrieb; Zeilen, die nicht passen, werden übergangen.
    static ArcadeScores parse(std::string_view text);

private:
    std::array<std::vector<ArcadeScore>, kArcadeLevels> tables_;
};

// Namenseingabe wie am Automaten: Buchstabe wählen, bestätigen, zurücknehmen.
class NameEntry {
public:
    const std::string& name() const { return name_; }
    char letter() const { return letter_; }
    bool done() const { return name_.size() >= kArcadeNameLength; }
    void next();       // nächster Buchstabe (A bis Z, dann wieder A)
    void previous();
    void confirm();    // übernimmt den gewählten Buchstaben
    void erase();      // nimmt den letzten zurück

private:
    std::string name_;
    char letter_ = 'A';
};

}  // namespace garfield::game
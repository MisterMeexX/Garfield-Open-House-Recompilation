#pragma once

// Das Minispiel „Garfields Videospiel“ aus VIDGAME.PAK. Die Regeln stammen aus dem Programm SLES_528.43
// (Klassen von 0x37E4B0 bis 0x38A000, Zustandsmaschine 0x37F100, Zustandswechsel 0x380860):
//
//  * Ein Spiel wie „Columns“: Ein Brunnen aus 5 Spalten und 16 Zeilen (Zellen 50 x 50), in den Dreierstapel
//    farbiger Würfel (block1 bis block8) fallen. Die drei Würfel eines Stapels sind verschieden.
//  * Links/rechts verschiebt den Stapel, eine Taste vertauscht die Würfel zyklisch (178), eine zweite
//    lässt ihn schneller fallen (Beschleunigung 2,1 je Bild). Beim Aufsetzen klingt 163.
//  * Drei oder mehr gleiche Würfel in einer Reihe (waagerecht, senkrecht, beide Diagonalen) verschwinden. Pro
//    Runde zählt n Würfel dreieckig: n(n+1)/2 mal (Stufe + 1). Danach rutschen die Würfel nach, die Suche beginnt
//    von vorn (Kettenreaktion). Am Ende des Zuges kommen die Punkte aller Runden aufs Konto (Ton 169); ab 13
//    Punkten erscheint ein Lob (Text 149 bis 151 zufällig: GOOD JOB / OUTSTANDING / SUPERB).
//  * Stufen (Text 140 bis 142): leicht = 5 Farben und 6 Einheiten je Bild, normal = 6 Farben und 8, schwer =
//    8 Farben und 10 (bei 50 Bildern je Sekunde).
//  * Neuer Stapel in einer zufälligen Spalte; ist deren Zeile 13 belegt, kommt die nächste Spalte an die Reihe.
//    Sind alle fünf belegt, ist das Spiel aus (Text 152, danach „FINAL SCORE“ 155 und, wenn der Punktestand
//    über dem schlechtesten der Liste liegt, 153 mit Namenseingabe).
//
// Nicht aus dem Programm: Größe der Highscore-Liste und Namenslänge (fünf Einträge zu drei Buchstaben).
// Eine Belohnung für den Highscore im Hauptspiel gibt es im Programm nicht (kein Aufruf außerhalb der
// Minispiel-Klassen). Dieses Modul kennt keine Grafik. Koordinaten: x nach rechts, y nach oben, Mitte des
// Brunnens im Ursprung.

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

inline constexpr int kWellColumns = 5;
inline constexpr int kWellRows = 16;
inline constexpr float kCell = 50.0F;
inline constexpr int kStackSize = 3;
inline constexpr int kSpawnRow = 13;  // ist diese Zelle belegt, ist die Spalte gesperrt

struct ArcadeRules {
    int types = 5;           // verschiedene Würfelfarben
    float unitsPerFrame = 6.0F;
};
ArcadeRules arcadeRules(ArcadeLevel level);

enum class ArcadeEvent { Rotated, Landed, Scored, Praise, GameOver };
enum class ArcadePhase { Falling, Clearing, Over };

struct ArcadeCell {
    int col = 0;
    int row = 0;
};

// Punkte einer Runde, in der `cleared` Würfel verschwinden.
int roundScore(ArcadeLevel level, int cleared);

// Mitte der Zelle im Brunnen.
float cellX(int column);
float cellY(int row);

class ArcadeGame {
public:
    ArcadeGame(ArcadeLevel level, std::uint32_t seed);

    ArcadeLevel level() const { return level_; }
    ArcadePhase phase() const { return phase_; }
    int score() const { return score_; }

    // Würfeltyp in der Zelle (0 bis types-1) oder -1.
    int cell(int column, int row) const;
    // Zellen, die gerade verschwinden (leer, wenn nichts passiert).
    const std::vector<ArcadeCell>& clearing() const { return marked_; }

    // Der fallende Stapel; sein oberster Würfel hat die Höhe ``stackY()``, die anderen liegen je 50 darunter.
    bool hasStack() const { return phase_ == ArcadePhase::Falling && stackActive_; }
    int stackColumn() const { return stackColumn_; }
    float stackY() const { return stackY_; }
    const std::array<int, kStackSize>& stackTypes() const { return stackTypes_; }

    // ``move`` -1/0/1 verschiebt um eine Spalte, ``rotate`` vertauscht die Würfel, ``fast`` beschleunigt.
    std::vector<ArcadeEvent> update(float seconds, int move, bool rotate, bool fast);

    // Das Lob nach einem Zug mit mindestens 13 Punkten: 0 = GOOD JOB, 1 = OUTSTANDING, 2 = SUPERB (Text 149 + n).
    std::optional<int> takePraise();

private:
    int& at(int column, int row) { return grid_[static_cast<std::size_t>(row * kWellColumns + column)]; }
    bool free(int column, int row) const;
    bool spawn();
    bool canMoveTo(int column) const;
    int restRow(int column) const;
    void land(std::vector<ArcadeEvent>& events);
    // Sucht Dreierreihen; trägt sie in ``marked_`` ein und gibt die Punkte der Runde zurück.
    int findMatches();
    void settle();
    std::uint32_t random();

    ArcadeLevel level_;
    ArcadeRules rules_;
    ArcadePhase phase_ = ArcadePhase::Falling;
    std::array<int, kWellColumns * kWellRows> grid_{};
    std::vector<ArcadeCell> marked_;
    int score_ = 0;
    int turnScore_ = 0;
    bool stackActive_ = false;
    int stackColumn_ = 0;
    float stackY_ = 0.0F;
    float stackSpeed_ = 0.0F;  // Einheiten je Sekunde, nach unten
    std::array<int, kStackSize> stackTypes_{};
    float clearTimer_ = 0.0F;
    std::optional<int> praise_;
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
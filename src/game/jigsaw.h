#pragma once

// Eines der drei Puzzle-Bretter. Wie im Spiel liegen die Teile in einem Fach und werden einzeln
// durchgeblättert, gegriffen, mit der Hand über das Brett geführt und abgelegt; sie rasten nur an
// ihrem richtigen Platz ein (0x3788C0 mischt, 0x3793B0 schneidet). Die Bretter haben 48, 30 und 20 Teile
// (jigbit01 bis 03); das Fach liegt in der Reihenfolge einer festen Mischung.
//
// Wo ein Teil hingehört, liefert die Maske des Spiels (setTargets); ohne sie gilt ein gleichmäßiges
// Raster, wie es die Vorlagen ungefähr haben.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "game/jigsaw_cut.h"

namespace garfield::game {

inline constexpr float kJigsawWidth = 426.0F;  // Größe des Bretts in Bildpunkten (jigplc01 bis 03)
inline constexpr float kJigsawHeight = 321.0F;
inline constexpr float kJigsawSnap = 16.0F;    // so nah muss die Mitte des Teils am Platz liegen

enum class Drop { Nothing, Picked, Placed, Rejected, Done };

class JigsawBoard {
public:
    // `board` von 0 bis 2.
    JigsawBoard(int board, std::uint32_t seed);

    int board() const { return board_; }
    int pieces() const { return static_cast<int>(targets_.size()); }
    // Plätze der Teile (Mitten im Bild des Bretts); die Zahl muss zu pieces() passen.
    void setTargets(std::span<const JigsawPoint> targets);
    JigsawPoint target(int piece) const { return targets_.at(static_cast<std::size_t>(piece)); }

    bool isPlaced(int piece) const { return placed_.at(static_cast<std::size_t>(piece)); }
    int placed() const;
    bool solved() const { return placed() == pieces(); }

    // Die Teile im Fach (noch nicht gelegt) und das gewählte.
    std::span<const int> tray() const { return tray_; }
    std::optional<int> current() const;
    void browse(int step);

    // Die Hand liegt im Bild des Bretts; mit einem Teil darin zieht sie es mit.
    JigsawPoint hand() const { return hand_; }
    void moveHand(float dx, float dy);
    bool carrying() const { return carrying_; }

    // Greift das gewählte Teil oder legt das gehaltene ab. Es rastet nur in der Nähe seines Platzes ein.
    Drop accept();
    // Legt das gehaltene Teil zurück ins Fach; false, wenn die Hand leer war.
    bool giveBack();

    void solve();  // legt alle Teile an ihren Platz (beim Laden eines Spielstands)
    // Die bereits gelegten Teile (aufsteigend) und ihre Wiederherstellung aus einem Spielstand; Nummern außerhalb
    // des Bretts werden übergangen, ein gehaltenes Teil geht zurück ins Fach.
    std::vector<int> placedPieces() const;
    void restore(std::span<const int> placed);

private:
    int board_;
    std::vector<JigsawPoint> targets_;
    std::vector<bool> placed_;
    std::vector<int> tray_;
    std::vector<int> order_;  // feste Mischung aller Teile
    std::size_t trayIndex_ = 0;
    JigsawPoint hand_{kJigsawWidth / 2.0F, kJigsawHeight / 2.0F};
    bool carrying_ = false;
    std::uint32_t seed_;

    void rebuildTray();
};

// Am Puzzletisch (AI_JIGPUZZLE, 0x3F0D40) verlangt das Spiel mindestens 50 der 60 Teile.
inline constexpr std::size_t kPiecesForTable = 50;

// Welches Brett der Tisch öffnet: das nächste ungelöste in der Reihenfolge 20, 30, 48 Teile (also die
// Bretter 2, 1, 0); keines, solange zu wenige Teile gefunden sind oder alle gelöst sind.
std::optional<std::size_t> boardToOpen(std::size_t piecesFound, std::span<const JigsawBoard> boards);

}  // namespace garfield::game
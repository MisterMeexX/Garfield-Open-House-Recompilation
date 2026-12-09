#pragma once

// Spielstand als kleine Textdatei. Er enthält nur, was der Spieler verändert hat, in Namen aus den
// Leveldaten; Koordinaten gelten im Root-Transform, unter dem gespeichert wurde.

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/math.h"

namespace garfield::world {

struct SaveState {
    struct Taken {
        int level = 0;
        std::string name;
    };

    struct Dropped {
        int level = 0;
        std::string name;
        core::Vec3 position;
    };

    struct ChestItem {
        std::string chest;
        std::string item;
    };

    int level = 0;
    core::Vec3 feet;
    bool unlockedAll = false;
    std::vector<Taken> taken;                            // aufgehobene Gegenstände
    std::vector<std::string> delivered;                  // zurückgestellte Gegenstände
    std::vector<ChestItem> chest;                        // in den 3 Truhen gelagerte Gegenstände
    std::vector<Dropped> dropped;                        // abgelegte Gegenstände
    std::vector<std::pair<std::string, float>> movables;  // zurückgelegter Weg
    std::vector<Taken> revealed;                         // erschienen, aber noch nicht aufgehoben
    int arlene = 0;                                      // abgegebene Blumensträuße
    bool raceWon = false;
    bool aerialFixed = false;
};

std::string writeSave(const SaveState& state);
// Wirft core::FormatError bei unbekanntem Kopf oder kaputten Zeilen.
SaveState parseSave(std::string_view text);

}  // namespace garfield::world

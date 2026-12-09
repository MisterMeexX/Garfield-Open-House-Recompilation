#pragma once

// Jons Aufgabenliste mit den Zeilen des Originals (Textnummern 56 bis 76).

#include <cstddef>
#include <vector>

#include "world/explorer.h"

namespace garfield::game {

struct Task {
    int textId = 0;
    bool done = false;
};

inline constexpr std::size_t kJigsawBoards = 3;

// `boardsSolved` zählt die zusammengesetzten Puzzle-Bretter. Aufgaben, deren Raum in den geladenen
// Leveln nicht vorkommt, gelten als offen.
std::vector<Task> taskList(const world::Explorer& explorer, std::size_t boardsSolved);

// Sind alle vier Lasagne-Zutaten in der Küche?
bool lasagnaComplete(const world::Errands& errands);
// Sind alle Puzzleteile gefunden?
bool allPiecesFound(const world::Explorer& explorer);

}  // namespace garfield::game

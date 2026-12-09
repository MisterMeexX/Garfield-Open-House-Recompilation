#pragma once

// Objekte, die nicht in den Leveldaten stehen, sondern die das Originalprogramm an fest eincodierten
// Stellen erzeugt. Sie werden wie .ape-Text beschrieben und laufen damit durch denselben Weg wie
// alles andere, einschließlich Root-Node des Levels.

#include <string_view>

namespace garfield::world {

inline constexpr int kGardenLevel = 11;

// Leer, wenn das Programm in `level` nichts dazusetzt.
std::string_view scriptObjects(int level);

}  // namespace garfield::world

#pragma once

// Welcher Schlüssel welche Tür aufschließt.

#include <span>
#include <string_view>

namespace garfield::world {

struct Lock {
    std::string_view key;   // NAME des AI_KEY
    std::string_view door;  // NAME der Tür
    std::string_view room;  // wohin sie führt
};

// Die Daten nennen diese Zuordnung nicht. Sie ist aus Namen, Türnummern (ID) und Fundorten
// erschlossen (siehe WORLD_ARCHITECTURE.md) und nicht aus dem Programm gelesen.
std::span<const Lock> locks();

}  // namespace garfield::world

#pragma once

// Jedes Level bringt Stellvertreter für das mit, was außerhalb liegt: Sichtblenden statt der
// Außenwelt, feste Türen statt der beweglichen des Nachbarlevels und eine grobe Kopie des anderen
// Geschosses. Werden mehrere Level zusammen gezeigt, verdecken sie das Echte.

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "core/math.h"
#include "world/doors.h"
#include "world/level.h"

namespace garfield::world {

// Der Garten ist die wirkliche Außenwelt.
inline constexpr int kGardenLevel = 11;

// Die beiden Geschosse, die einander nachbilden, und die Bodenhöhe des oberen (Level-Koordinaten).
inline constexpr int kGroundFloorLevel = 3;
inline constexpr int kFirstFloorLevel = 4;
inline constexpr float kFirstFloorHeight = 331.0F;

// Die Dreiecke, die `door` als feste Kulisse nachbilden: eine Fläche in Türgröße samt dem, was auf
// ihr sitzt (Knauf). Leer, wenn es keine solche Fläche gibt.
std::vector<std::size_t> findStaticDoor(std::span<const std::array<core::Vec3, 3>> triangles,
                                        const DoorCopy& door);

// Je Weltdreieck (Sektor für Sektor): die Level-ID, neben der es nicht gezeigt werden soll, sonst 0.
// `doors` sind die Türen aller geladenen Level; die eigenen werden übergangen.
std::vector<int> findStandIns(const Level& level, std::span<const DoorCopy> doors);

}  // namespace garfield::world

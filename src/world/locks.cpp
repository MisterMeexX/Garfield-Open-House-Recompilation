#include "world/locks.h"

#include <array>

namespace garfield::world {
namespace {

// In der Reihenfolge der Tür-IDs. Ohne Schlüssel und damit offen: die Türen zum Den (ID 0) und
// die Haustür (ID 9).
constexpr std::array<Lock, 10> kLocks{{
    {"SBkey", "SBdoor", "Kleines Schlafzimmer"},
    {"Bkey", "GF_Bdoor", "Keller"},
    {"MBkey", "MBdoor", "Elternschlafzimmer"},
    {"GRkey", "LA_GRdoor", "Spielzimmer"},
    {"BGkey", "UT_FGdoor", "Hintergarten"},
    {"BaseKey", "BAdoor", "Bad"},
    {"GAkey", "UT_GAdoor", "Garage"},
    {"ATkey", "FF_ATdoor", "Dachboden"},
    {"GHkey", "GRNdoor", "Gewächshaus"},
    {"BLkey", "FF_BLdoor", "Balkon"},
}};

}  // namespace

std::span<const Lock> locks() { return kLocks; }

}  // namespace garfield::world

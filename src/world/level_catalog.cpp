#include "world/level_catalog.h"

#include <array>

namespace garfield::world {
namespace {

using std::string_view_literals::operator""sv;

constexpr std::array kBasement{"base.ape"sv, "bcoll.ape"sv};
constexpr std::array kGround{
    "groundfl/gfcoll.ape"sv,    "kitchen/kitchen.ape"sv,  "kitchen/kitchen2/kiport.ape"sv,
    "lounge/lounge.ape"sv,      "lounge/return/loport.ape"sv, "utility/utility.ape"sv,
    "utility/utport.ape"sv,     "hallway/hallway.ape"sv,  "hallway/haport.ape"sv};
constexpr std::array kFirst{
    "ffcoll.ape"sv,             "landing/landing.ape"sv,  "landing/laport.ape"sv,
    "master/masterbd.ape"sv,    "master/mb2/mbport.ape"sv, "bathroom/bathroom.ape"sv,
    "bathroom/baport.ape"sv,    "smallbed/smallbed.ape"sv, "smallbed/sb2/sbport.ape"sv};
constexpr std::array kAttic{"attic1.ape"sv, "atport.ape"sv, "return/atcoll.ape"sv,
                            "return/attics2.ape"sv};
constexpr std::array kGarden{"main/fgarden1.ape"sv, "main/fgarden2.ape"sv, "main/fgarden3.ape"sv,
                             "main/fgport.ape"sv,   "gcoll.ape"sv,         "main/fgarden4.ape"sv};
constexpr std::array kGarage{"ape/gacoll.ape"sv, "ape/garage.ape"sv, "ape/gaport.ape"sv};
constexpr std::array kGames{"gr2/grcoll.ape"sv, "games.ape"sv, "gr2/grport.ape"sv};
constexpr std::array kDen{"bin/dcoll.ape"sv, "den.ape"sv, "bin/dport.ape"sv};

const std::array<LevelDescriptor, 8> kLevels{{
    {2, "basement", "BASEMENT.PAK", "world.rws", "cmesh.bin", "cammesh.bin", kBasement},
    {3, "ground", "GROUND.PAK", "world.rws", "cmesh.bin", "camclis.bin", kGround, core::Vec3{-10805.0F, -3000.0F, -7076.0F}},
    {4, "first", "FIRST.PAK", "ffworld.rws", "ffcmesh.bin", "ffcam.bin", kFirst, core::Vec3{-7204.0F, 727.0F, 299.0F}},
    {5, "attic", "ATTIC.PAK", "bin/attics.rws", "bin/cmesh.bin", "bin/cammesh.bin", kAttic, core::Vec3{-2594.0F, 5947.0F, -201.0F}},
    {11, "garden", "GARDEN.PAK", "main/fgarden.rws", "main/fgarden.bin", "main/fgcamcol.bin", kGarden,
     core::Vec3{-7091.0F, -4482.0F, -20733.0F}},
    {12, "garage", "GARAGE.PAK", "garage.rws", "garage.bin", "garcam.bin", kGarage},
    {13, "games", "GAMES.PAK", "gr2/groom.rws", "gr2/grmesh.bin", "gr2/grcam.bin", kGames, core::Vec3{-10805.0F, -3000.0F, -7076.0F}},
    {14, "den", "DEN.PAK", "bin/newden.rws", "bin/newden.bin", "bin/dencam.bin", kDen},
}};

}  // namespace

std::span<const LevelDescriptor> levelCatalog() { return kLevels; }

}  // namespace garfield::world

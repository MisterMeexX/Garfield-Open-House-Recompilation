#include "game/tasks.h"

#include <algorithm>
#include <array>
#include <string_view>

#include "core/text.h"

namespace garfield::game {
namespace {

using world::Errands;
using world::PickupKind;

constexpr std::array<std::string_view, 4> kIngredients{"KIpasta", "KIbeef", "KIcheese", "KIsauce"};
// Im Keller liegen zwei Räume in derselben Objektdatei; diese Dinge gehören in den Heizungsraum.
constexpr std::array<std::string_view, 2> kFurnaceRoom{"Fuse", "ValveWheel"};
constexpr std::string_view kGameDisc = "GRGCD01";

struct Room {
    int textId;
    std::string_view file;  // Ende des Namens der Objektdatei
    int part;               // Keller: 1 Fitnessraum, 2 Heizungsraum; sonst 0
};

constexpr std::array<Room, 12> kRooms{{
    {56, "base.ape", 1},      {57, "base.ape", 2},      {58, "kitchen.ape", 0}, {59, "utility.ape", 0},
    {60, "garage.ape", 0},    {61, "lounge.ape", 0},    {62, "den.ape", 0},     {63, "masterbd.ape", 0},
    {64, "smallbed.ape", 0},  {65, "games.ape", 0},     {66, "bathroom.ape", 0}, {67, "attic1.ape", 0},
}};

template <std::size_t Size>
bool listed(const std::array<std::string_view, Size>& names, std::string_view name) {
    return std::ranges::any_of(names, [name](std::string_view n) { return core::equalsIgnoreCase(n, name); });
}

bool endsWith(std::string_view text, std::string_view ending) {
    return text.size() >= ending.size() &&
           core::equalsIgnoreCase(text.substr(text.size() - ending.size()), ending);
}

bool roomTidy(const Errands& errands, const Room& room) {
    bool any = false;
    for (std::size_t i = 0; i < errands.spots().size(); ++i) {
        const auto& spot = errands.spots()[i];
        // Die Küchenzutaten zählen für die Lasagne, nicht fürs Aufräumen.
        if (!endsWith(spot.room, room.file) || listed(kIngredients, spot.item) ||
            (room.part != 0 && listed(kFurnaceRoom, spot.item) != (room.part == 2))) {
            continue;
        }
        any = true;
        if (!errands.isFilled(i)) {
            return false;
        }
    }
    return any;
}

}  // namespace

bool lasagnaComplete(const Errands& errands) {
    return std::ranges::all_of(kIngredients, [&errands](std::string_view item) { return errands.delivered(item); });
}

bool allPiecesFound(const world::Explorer& explorer) {
    bool any = false;
    for (std::size_t i = 0; i < explorer.pickups().size(); ++i) {
        if (explorer.pickups()[i].kind == PickupKind::JigsawPiece) {
            any = true;
            if (!explorer.isTaken(i)) {
                return false;
            }
        }
    }
    return any;
}

std::vector<Task> taskList(const world::Explorer& explorer, std::size_t boardsSolved) {
    std::vector<Task> tasks;
    for (const auto& room : kRooms) {
        tasks.push_back({room.textId, roomTidy(explorer.errands(), room)});
    }
    bool windups = false;
    for (const auto& item : explorer.pickups()) {
        windups = windups || item.kind == PickupKind::Windup;
    }
    tasks.push_back({68, lasagnaComplete(explorer.errands())});
    tasks.push_back({69, explorer.raceWon()});
    tasks.push_back({70, explorer.arlene().stage() >= 1});
    tasks.push_back({71, explorer.arlene().stage() >= 2});
    tasks.push_back({72, explorer.arlene().stage() >= 3});
    tasks.push_back({73, boardsSolved >= kJigsawBoards});
    tasks.push_back({74, windups && explorer.windupsLeft() == 0});
    tasks.push_back({75, explorer.aerialFixed()});
    tasks.push_back({76, explorer.errands().delivered(kGameDisc)});
    return tasks;
}

}  // namespace garfield::game

#include "world/script_objects.h"

namespace garfield::world {
namespace {

// Tomatensoße: Arlenes Belohnung (Aufruf bei 0x3FE940). Nudeln: Preis für das gewonnene Rennen
// (Aufruf bei 0x402CB8).
constexpr std::string_view kGarden =
    "SCRIPT_COLLECT\n"
    "POS 19968.0, -184.0, 2720.0\n"
    "NAME \"KIsauce\"\n"
    "END\n"
    "SCRIPT_COLLECT\n"
    "POS 1606.0, -4767.0, 24098.0\n"
    "NAME \"KIpasta\"\n"
    "END\n";

}  // namespace

std::string_view scriptObjects(int level) {
    return level == kGardenLevel ? kGarden : std::string_view{};
}

}  // namespace garfield::world

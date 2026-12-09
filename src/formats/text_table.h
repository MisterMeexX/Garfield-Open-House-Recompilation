#pragma once

// Textdateien des Spiels (.lng und .spc in STARTUP.PAK): UTF-16LE, durch Nullzeichen getrennt.
// Der Index eines Eintrags ist die Textnummer, die auch das Originalprogramm verwendet; .lng hält
// den Text, .spc unter derselben Nummer den Namen der Sprachaufnahme.

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace garfield::formats {

// Alle Einträge als UTF-8. Wirft FormatError bei ungerader Länge.
std::vector<std::string> parseTextTable(std::span<const std::byte> data);

}  // namespace garfield::formats

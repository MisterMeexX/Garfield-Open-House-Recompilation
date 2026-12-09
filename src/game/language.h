#pragma once

// Sprachen der Disc: Texte und Namen der Sprachaufnahmen aus STARTUP.PAK. Welche Sprachen es gibt,
// entscheidet allein das Archiv; die eigenen Menütexte stehen in ui_text.h.

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "formats/pak_archive.h"

namespace garfield::game {

enum class Language { English, German, French, Spanish, Italian, Dutch };
inline constexpr std::size_t kLanguageCount = 6;

struct LanguageInfo {
    Language id;
    std::string_view code;        // für die Einstellungsdatei
    std::string_view file;        // fonts/<file>.lng und .spc in STARTUP.PAK
    std::string_view nativeName;  // Anzeige in der Auswahl
    std::string_view speechFile;  // in DATA/AUDIO/SPEECH
};

const LanguageInfo& infoOf(Language language);
// Sprache mit diesem Kürzel, sonst Englisch.
Language languageFromCode(std::string_view code);
// Alle Sprachen, deren Textdatei im Archiv liegt.
std::vector<Language> availableLanguages(const formats::PakArchive& startup);

// Nummer der Tonspur dieser Sprache in INTRO/WON/LOSE.PSS (Reihenfolge des Originalprogramms, 0x3C1A10).
// Für Niederländisch gibt es als Intro eine eigene Datei mit nur einer Spur.
int videoTrack(Language language);

// Die Texte einer Sprache. Die Nummern sind die des Originalprogramms.
class Texts {
public:
    Texts() = default;
    Texts(std::vector<std::string> lines, std::vector<std::string> speech)
        : lines_(std::move(lines)), speech_(std::move(speech)) {}

    static Texts load(const formats::PakArchive& startup, Language language);

    // Text ohne die typografischen Anführungszeichen um gesprochene Zeilen; leer, wenn unbekannt.
    std::string_view line(int id) const;
    // Name der Sprachaufnahme, etwa "2803.wav"; leer, wenn die Zeile nicht vertont ist.
    std::string_view speech(int id) const;
    bool empty() const { return lines_.empty(); }

private:
    std::vector<std::string> lines_;
    std::vector<std::string> speech_;
};

}  // namespace garfield::game

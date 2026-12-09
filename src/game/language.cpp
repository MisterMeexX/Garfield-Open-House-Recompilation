#include "game/language.h"

#include "core/unicode.h"
#include "formats/text_table.h"

namespace garfield::game {
namespace {

// Niederländisch hat auf der Disc Texte, aber keine eigenen Aufnahmen: es spricht Englisch.
constexpr std::array<LanguageInfo, kLanguageCount> kLanguages{{
    {Language::English, "en", "english", "English", "SPEECH.BIN"},
    {Language::German, "de", "german", "Deutsch", "GERMAN.BIN"},
    {Language::French, "fr", "french", "Fran\xC3\xA7" "ais", "FRENCH.BIN"},
    {Language::Spanish, "es", "spanish", "Espa\xC3\xB1ol", "SPANISH.BIN"},
    {Language::Italian, "it", "italian", "Italiano", "ITALIAN.BIN"},
    {Language::Dutch, "nl", "dutch", "Nederlands", "SPEECH.BIN"},
}};

std::string path(std::string_view file, std::string_view extension) {
    return "fonts/" + std::string(file) + std::string(extension);
}

bool isQuote(char32_t code) { return code == '"' || code == 0x201C || code == 0x201D || code == 0x201E; }

}  // namespace

const LanguageInfo& infoOf(Language language) { return kLanguages[static_cast<std::size_t>(language)]; }

int videoTrack(Language language) {
    switch (language) {
    case Language::English: return 0;
    case Language::French: return 1;
    case Language::German: return 2;
    case Language::Italian: return 3;
    case Language::Spanish: return 4;
    case Language::Dutch: return 5;
    }
    return 0;
}

Language languageFromCode(std::string_view code) {
    for (const auto& info : kLanguages) {
        if (info.code == code) {
            return info.id;
        }
    }
    return Language::English;
}

std::vector<Language> availableLanguages(const formats::PakArchive& startup) {
    std::vector<Language> found;
    for (const auto& info : kLanguages) {
        if (startup.contains(path(info.file, ".lng"))) {
            found.push_back(info.id);
        }
    }
    return found;
}

Texts Texts::load(const formats::PakArchive& startup, Language language) {
    const auto file = infoOf(language).file;
    auto lines = formats::parseTextTable(startup.file(path(file, ".lng")));
    std::vector<std::string> speech;
    if (startup.contains(path(file, ".spc"))) {
        speech = formats::parseTextTable(startup.file(path(file, ".spc")));
    }
    return Texts(std::move(lines), std::move(speech));
}

std::string_view Texts::line(int id) const {
    if (id < 0 || static_cast<std::size_t>(id) >= lines_.size()) {
        return {};
    }
    std::string_view text = lines_[static_cast<std::size_t>(id)];
    // Anführungszeichen am Anfang und Ende, in den Daten nicht immer paarig.
    while (!text.empty()) {
        std::size_t next = 0;
        if (!isQuote(core::nextUtf8(text, next))) {
            break;
        }
        text.remove_prefix(next);
    }
    while (!text.empty()) {
        std::size_t last = text.size() - 1;
        while (last > 0 && (static_cast<unsigned char>(text[last]) & 0xC0) == 0x80) {
            --last;
        }
        std::size_t next = last;
        const char32_t code = core::nextUtf8(text, next);
        if (!isQuote(code) && code != ' ') {
            break;
        }
        text.remove_suffix(text.size() - last);
    }
    return text;
}

std::string_view Texts::speech(int id) const {
    if (id < 0 || static_cast<std::size_t>(id) >= speech_.size()) {
        return {};
    }
    return speech_[static_cast<std::size_t>(id)];
}

}  // namespace garfield::game

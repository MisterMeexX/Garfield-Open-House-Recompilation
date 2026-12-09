#include "formats/cng_font.h"

#include <algorithm>
#include <cstdint>
#include <string_view>

#include "core/byte_reader.h"
#include "core/error.h"

namespace garfield::formats {
namespace {

constexpr std::size_t kRecordSize = 24;

// Grundbuchstabe zu den Akzentzeichen aus Latin-1; 0 ohne Ersatz.
char32_t plain(char32_t code) {
    // U+00C0 bis U+00FF; '.' = kein Ersatz.
    constexpr std::string_view kBase = "AAAAAA.CEEEEIIII.NOOOOO.OUUUUY..aaaaaa.ceeeeiiii.nooooo.ouuuuy.y";
    if (code >= 0xC0 && code <= 0xFF) {
        const char base = kBase[code - 0xC0];
        return base == '.' ? 0 : static_cast<char32_t>(base);
    }
    switch (code) {
        case 0x2018:
        case 0x2019: return U'\'';
        case 0x201C:
        case 0x201D:
        case 0x201E: return U'"';
        case 0x2013:
        case 0x2014: return U'-';
        default: return 0;
    }
}

}  // namespace

CngFont CngFont::parse(std::span<const std::byte> data) {
    if (data.empty() || data.size() % kRecordSize != 0) {
        throw core::FormatError("Schrift: Länge passt nicht zu 24-Byte-Einträgen");
    }
    core::ByteReader reader(data);
    CngFont font;
    float uPerPixel = 0.0F;
    for (std::size_t i = 0; i < data.size() / kRecordSize; ++i) {
        CngGlyph glyph;
        glyph.u0 = reader.read<float>();
        glyph.v0 = reader.read<float>();
        glyph.u1 = reader.read<float>();
        glyph.v1 = reader.read<float>();
        glyph.width = reader.read<std::uint16_t>();
        glyph.height = reader.read<std::uint16_t>();
        const char32_t code = reader.read<std::uint16_t>();
        reader.bytes(2);  // Füllung
        // In den Dateien der Disc hat '&' Breite 0 und ein u1 links von u0. Die Breite wird dann
        // nach dem Maßstab der übrigen Zeichen aus der Höhe geschätzt.
        if (glyph.width == 0 && glyph.u1 < glyph.u0) {
            glyph.width = glyph.height * 3 / 4;
            glyph.u1 = std::min(1.0F, glyph.u0 + static_cast<float>(glyph.width) * uPerPixel);
        } else if (glyph.width > 1 && glyph.u1 > glyph.u0) {
            uPerPixel = (glyph.u1 - glyph.u0) / static_cast<float>(glyph.width - 1);
        }
        const bool inside = glyph.u0 >= 0.0F && glyph.v0 >= 0.0F && glyph.u1 <= 1.0F && glyph.v1 <= 1.0F &&
                            glyph.u1 >= glyph.u0 && glyph.v1 >= glyph.v0;
        if (!inside) {
            throw core::FormatError("Schrift: Ausschnitt außerhalb des Bildes");
        }
        font.height_ = std::max(font.height_, glyph.height);
        font.glyphs_[code] = glyph;
    }
    return font;
}

const CngGlyph* CngFont::find(char32_t code) const {
    for (const char32_t candidate : {code, plain(code), U'?'}) {
        if (const auto found = glyphs_.find(candidate); candidate != 0 && found != glyphs_.end()) {
            return &found->second;
        }
    }
    return nullptr;
}

}  // namespace garfield::formats

#pragma once

// Die Menüschrift des Spiels (FRONTEND.PAK, fonts/cng/<sprache>l.cng): je Zeichen 24 Byte mit
// Ausschnitt im gleichnamigen PNG (u0, v0, u1, v1), Breite, Höhe und UTF-16-Code.

#include <cstddef>
#include <map>
#include <span>

namespace garfield::formats {

struct CngGlyph {
    float u0 = 0.0F;
    float v0 = 0.0F;
    float u1 = 0.0F;
    float v1 = 0.0F;
    int width = 0;  // in Pixeln des PNG
    int height = 0;
};

class CngFont {
public:
    CngFont() = default;
    static CngFont parse(std::span<const std::byte> data);  // wirft core::FormatError

    // Das Zeichen, sonst sein Buchstabe ohne Akzent, sonst "?"; nullptr, wenn auch das fehlt.
    const CngGlyph* find(char32_t code) const;
    int height() const { return height_; }  // Zeilenhöhe
    std::size_t size() const { return glyphs_.size(); }

private:
    std::map<char32_t, CngGlyph> glyphs_;
    int height_ = 0;
};

}  // namespace garfield::formats

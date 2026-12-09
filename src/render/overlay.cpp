#include "render/overlay.h"

#include <algorithm>

#include "core/unicode.h"

namespace garfield::render {
namespace {

// Die Zeichenbilder haben rundum Rand; so viel rücken Nachbarn zusammen (Anteil der Zeilenhöhe).
constexpr float kTracking = 0.06F;

float digitWidth(const formats::CngFont& font) {
    int widest = 0;
    for (char32_t digit = U'0'; digit <= U'9'; ++digit) {
        if (const auto* glyph = font.find(digit)) {
            widest = std::max(widest, glyph->width);
        }
    }
    return static_cast<float>(widest);
}

// Ruft `place(glyph, links, breite)` für jedes Zeichen auf und liefert die Gesamtbreite.
template <typename Place>
float layout(const formats::CngFont& font, std::string_view utf8, float size, bool monospaceDigits,
             const Place& place) {
    if (font.height() <= 0) {
        return 0.0F;
    }
    const float scale = size / static_cast<float>(font.height());
    const float digits = monospaceDigits ? digitWidth(font) : 0.0F;
    float pen = 0.0F;
    std::size_t position = 0;
    while (position < utf8.size()) {
        const char32_t code = core::nextUtf8(utf8, position);
        const auto* glyph = font.find(code);
        if (!glyph) {
            continue;
        }
        const float width = static_cast<float>(glyph->width) * scale;
        float advance = width;
        float shift = 0.0F;
        if (monospaceDigits && code >= U'0' && code <= U'9') {
            advance = digits * scale;
            shift = (advance - width) / 2.0F;
        }
        place(*glyph, pen + shift, width);
        pen += std::max(advance - size * kTracking, 0.0F);
    }
    return pen > 0.0F ? pen + size * kTracking : 0.0F;
}

}  // namespace

void Overlay::rect(float x, float y, float width, float height, std::uint32_t color) {
    quads_.push_back({kNoImage, x, y, width, height, 0.0F, 0.0F, 1.0F, 1.0F, color});
}

void Overlay::image(std::size_t texture, float x, float y, float width, float height, std::uint32_t color) {
    quads_.push_back({texture, x, y, width, height, 0.0F, 0.0F, 1.0F, 1.0F, color});
}

void Overlay::text(const Font& font, std::string_view utf8, float x, float y, float size, std::uint32_t color,
                   Align align, bool monospaceDigits) {
    if (!font.glyphs) {
        return;
    }
    if (align != Align::Left) {
        const float width = textWidth(*font.glyphs, utf8, size, monospaceDigits);
        x -= align == Align::Center ? width / 2.0F : width;
    }
    layout(*font.glyphs, utf8, size, monospaceDigits,
           [&](const formats::CngGlyph& glyph, float left, float width) {
               const float height = static_cast<float>(glyph.height) / static_cast<float>(font.glyphs->height()) * size;
               quads_.push_back(
                   {font.texture, x + left, y, width, height, glyph.u0, glyph.v0, glyph.u1, glyph.v1, color});
           });
}

float textWidth(const formats::CngFont& font, std::string_view utf8, float size, bool monospaceDigits) {
    return layout(font, utf8, size, monospaceDigits, [](const formats::CngGlyph&, float, float) {});
}

std::vector<std::string> wrapText(const formats::CngFont& font, std::string_view utf8, float size, float width) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t position = 0;
    while (position < utf8.size()) {
        const std::size_t end = std::min(utf8.find(' ', position), utf8.size());
        const std::string_view word = utf8.substr(position, end - position);
        position = end + 1;
        if (word.empty()) {
            continue;
        }
        std::string longer = line.empty() ? std::string(word) : line + " " + std::string(word);
        if (!line.empty() && textWidth(font, longer, size) > width) {
            lines.push_back(std::move(line));
            line = word;
        } else {
            line = std::move(longer);
        }
    }
    if (!line.empty()) {
        lines.push_back(std::move(line));
    }
    return lines;
}

}  // namespace garfield::render

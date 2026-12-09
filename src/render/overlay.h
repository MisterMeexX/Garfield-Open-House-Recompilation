#pragma once

// Zweidimensionale Anzeige über dem Bild: Rechtecke, Bilder und Text in Bildschirmpixeln
// (Ursprung links oben). Ohne Grafik-API; die Texturnummern vergibt der Renderer.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "formats/cng_font.h"

namespace garfield::render {

inline constexpr std::size_t kNoImage = static_cast<std::size_t>(-1);  // einfarbige Fläche

struct Quad {
    std::size_t texture = kNoImage;
    float x = 0.0F;
    float y = 0.0F;
    float width = 0.0F;
    float height = 0.0F;
    float u0 = 0.0F;
    float v0 = 0.0F;
    float u1 = 1.0F;
    float v1 = 1.0F;
    std::uint32_t color = 0xFFFFFFFF;  // R im niederwertigsten Byte
};

enum class Align { Left, Center, Right };

constexpr std::uint32_t rgba(unsigned r, unsigned g, unsigned b, unsigned a = 255) {
    return r | (g << 8) | (b << 16) | (a << 24);
}

struct Font {
    const formats::CngFont* glyphs = nullptr;
    std::size_t texture = kNoImage;
};

class Overlay {
public:
    void clear() { quads_.clear(); }
    const std::vector<Quad>& quads() const { return quads_; }

    void rect(float x, float y, float width, float height, std::uint32_t color);
    void image(std::size_t texture, float x, float y, float width, float height, std::uint32_t color = 0xFFFFFFFF);
    void add(const Quad& quad) { quads_.push_back(quad); }

    // Eine Zeile Text (UTF-8) mit Zeilenhöhe `size`. `x` ist je nach Ausrichtung linker Rand,
    // Mitte oder rechter Rand. `monospaceDigits` hält Uhren ruhig.
    void text(const Font& font, std::string_view utf8, float x, float y, float size,
              std::uint32_t color = 0xFFFFFFFF, Align align = Align::Left, bool monospaceDigits = false);

private:
    std::vector<Quad> quads_;
};

float textWidth(const formats::CngFont& font, std::string_view utf8, float size, bool monospaceDigits = false);

// Bricht an Leerzeichen um, sodass keine Zeile breiter als `width` ist (außer ein einzelnes Wort).
std::vector<std::string> wrapText(const formats::CngFont& font, std::string_view utf8, float size, float width);

}  // namespace garfield::render

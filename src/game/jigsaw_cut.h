#pragma once

// Zerlegt eine Puzzle-Maske (jigbit01 bis 03 im Archiv JIGSAW.PAK) in die einzelnen Teile. Jedes Teil
// ist darin eine zusammenhängende Fläche in einer eigenen Farbe, wie es das Spiel mit seiner
// Flutfüllung (0x379AE0) schneidet.

#include <cstdint>
#include <span>
#include <vector>

namespace garfield::game {

struct JigsawPoint {
    float x = 0.0F;
    float y = 0.0F;
};

// Ein Teil: Umrissbox in Pixeln des Bretts und die Deckung darin (255 innen, 0 außen).
struct PieceShape {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> coverage;  // width * height, zeilenweise

    JigsawPoint center() const {
        return {static_cast<float>(x) + static_cast<float>(width) * 0.5F,
                static_cast<float>(y) + static_cast<float>(height) * 0.5F};
    }
};

// `mask` sind RGBA-Pixel (R im niederwertigsten Byte), zeilenweise von oben. Flächen unter
// `minPixels` (Kantenglättung zwischen zwei Teilen) und durchsichtige Pixel zählen nicht. Die Teile
// kommen in der Reihenfolge, in der die Zeilenabtastung sie zuerst trifft.
std::vector<PieceShape> cutPieces(std::span<const std::uint32_t> mask, int width, int height, int minPixels = 64);

}  // namespace garfield::game
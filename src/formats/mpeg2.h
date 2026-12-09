#pragma once

// MPEG-2-Video (ISO/IEC 13818-2), soweit die Videos der Disc es brauchen: Main Profile, 4:2:0,
// Vollbild-Pictures mit Voll- oder Halbbild-Vorhersage und -DCT, I-, P- und B-Bilder.
// Nicht unterstützt: Halbbild-Pictures und Dual Prime.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace garfield::formats {

// Ein Bild in YCbCr 4:2:0. Die Ebenen sind auf ganze Makroblöcke aufgerundet; `width` und `height`
// geben den sichtbaren Teil an.
struct VideoFrame {
    int width = 0;
    int height = 0;
    int stride = 0;  // Breite der Y-Ebene; Cb und Cr sind halb so breit
    std::vector<std::uint8_t> y;
    std::vector<std::uint8_t> cb;
    std::vector<std::uint8_t> cr;
};

// Schreibt width × height Bildpunkte als RGBA (BT.601, Studiobereich).
void toRgba(const VideoFrame& frame, std::span<std::uint8_t> rgba);

class Mpeg2Decoder {
public:
    // `stream` muss so lange leben wie der Decoder. Wirft FormatError ohne gültigen Sequenzkopf.
    explicit Mpeg2Decoder(std::span<const std::uint8_t> stream);

    int width() const { return width_; }
    int height() const { return height_; }
    float framesPerSecond() const { return rate_; }

    // Das nächste Bild in Anzeigereihenfolge; nullptr am Ende. Gültig bis zum nächsten Aufruf.
    const VideoFrame* next();

private:
    struct Motion {
        bool forward = false;
        bool backward = false;
        bool field = false;
        std::array<std::array<std::array<int, 2>, 2>, 2> vector{};  // [Halbbild][Richtung][x, y]
        std::array<std::array<int, 2>, 2> select{};                 // [Halbbild][Richtung]
    };

    std::uint32_t peek(int bits) const;
    std::uint32_t get(int bits);
    void skip(int bits) { position_ += static_cast<std::size_t>(bits); }
    bool exhausted() const { return position_ >= stream_.size() * 8; }
    int nextStartCode();  // liest bis hinter den nächsten Startcode; -1 am Ende

    void sequenceHeader();
    void extension();
    void pictureHeader();
    void slice(int row);
    void macroblock(int address);
    void skipped(int address);
    void motionVectors(Motion& motion, int direction);
    int motionComponent(int prediction, int fCode);
    void block(int index, bool intra, int column, int row, bool fieldDct);
    void predict(const Motion& motion, int column, int row);
    void resetDc();
    void resetVectors() { predictors_ = {}; }

    std::span<const std::uint8_t> stream_;
    std::size_t position_ = 0;  // in Bit

    int width_ = 0;
    int height_ = 0;
    int columns_ = 0;  // Makroblöcke
    int rows_ = 0;
    float rate_ = 25.0F;
    std::array<std::uint8_t, 64> intraMatrix_{};
    std::array<std::uint8_t, 64> interMatrix_{};

    // Kopf des laufenden Pictures
    int type_ = 0;  // 1 I, 2 P, 3 B
    std::array<std::array<int, 2>, 2> fCode_{};
    int dcPrecision_ = 0;
    bool framePredOnly_ = true;
    bool concealment_ = false;
    bool nonLinearScale_ = false;
    bool intraVlc_ = false;
    bool alternateScan_ = false;
    bool decoding_ = false;  // Picture begonnen, noch nicht abgeschlossen

    // Zustand innerhalb eines Slice
    int scale_ = 2;
    std::array<int, 3> dc_{};
    std::array<std::array<std::array<int, 2>, 2>, 2> predictors_{};
    Motion previous_;

    std::array<VideoFrame, 3> frames_;
    int older_ = 0;   // Vorwärts-Referenz
    int newer_ = 1;   // Rückwärts-Referenz, wird nach ihren B-Bildern gezeigt
    int current_ = 2;
    int references_ = 0;
    bool flushed_ = false;
};

}  // namespace garfield::formats

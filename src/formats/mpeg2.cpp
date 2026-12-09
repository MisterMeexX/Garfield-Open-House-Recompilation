#include "formats/mpeg2.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/error.h"
#include "formats/mpeg2_tables.h"

namespace garfield::formats {
namespace {

using namespace mpeg2;

constexpr int kPictureStart = 0x00;
constexpr int kSliceFirst = 0x01;
constexpr int kSliceLast = 0xAF;
constexpr int kSequenceStart = 0xB3;
constexpr int kExtensionStart = 0xB5;
constexpr int kIPicture = 1;
constexpr int kPPicture = 2;
constexpr int kBPicture = 3;
constexpr int kLargest = 4096;  // größere Maße sind Datenmüll

int decode(const Vlc& table, std::uint32_t window, int& length) {
    const auto [value, bits] = table.find(window);
    if (bits == 0) {
        throw core::FormatError("ungültiger Code im Video");
    }
    length = bits;
    return value;
}

// Inverse diskrete Kosinustransformation, getrennt nach Zeilen und Spalten.
void inverseDct(std::array<int, 64>& values) {
    static const auto basis = [] {
        std::array<float, 64> table{};
        for (int x = 0; x < 8; ++x) {
            for (int u = 0; u < 8; ++u) {
                const float scale = u == 0 ? std::sqrt(0.125F) : 0.5F;
                table[static_cast<std::size_t>(x * 8 + u)] =
                    scale * std::cos((2.0F * static_cast<float>(x) + 1.0F) * static_cast<float>(u) *
                                     std::numbers::pi_v<float> / 16.0F);
            }
        }
        return table;
    }();
    std::array<float, 64> middle{};
    for (std::size_t row = 0; row < 8; ++row) {
        for (std::size_t u = 0; u < 8; ++u) {
            const int value = values[row * 8 + u];
            if (value == 0) {
                continue;
            }
            for (std::size_t x = 0; x < 8; ++x) {
                middle[row * 8 + x] += static_cast<float>(value) * basis[x * 8 + u];
            }
        }
    }
    for (std::size_t x = 0; x < 8; ++x) {
        for (std::size_t y = 0; y < 8; ++y) {
            float sum = 0.0F;
            for (std::size_t v = 0; v < 8; ++v) {
                sum += middle[v * 8 + x] * basis[y * 8 + v];
            }
            values[y * 8 + x] = static_cast<int>(std::floor(sum + 0.5F));
        }
    }
}

std::uint8_t clampByte(int value) { return static_cast<std::uint8_t>(std::clamp(value, 0, 255)); }

// Ein Rechteck aus der Referenz mit Halbpunkt-Genauigkeit. `average` mittelt mit dem, was schon
// im Ziel steht (zweite Richtung eines B-Bilds). `step` ist 2 für ein einzelnes Halbbild.
void copyBlock(const std::vector<std::uint8_t>& source, std::vector<std::uint8_t>& target, int stride, int planeHeight,
               int x, int y, int width, int height, int vectorX, int vectorY, int sourceField, int targetField,
               int step, bool average) {
    const int lines = planeHeight / step;
    const int wholeX = vectorX >> 1;
    const int wholeY = vectorY >> 1;
    const bool halfX = (vectorX & 1) != 0;
    const bool halfY = (vectorY & 1) != 0;
    const auto sample = [&](int sx, int sy) {
        sx = std::clamp(sx, 0, stride - 1);
        sy = std::clamp(sy, 0, lines - 1);
        return static_cast<int>(source[static_cast<std::size_t>((sy * step + sourceField) * stride + sx)]);
    };
    for (int row = 0; row < height; ++row) {
        const int sy = y + row + wholeY;
        auto* out = &target[static_cast<std::size_t>(((y + row) * step + targetField) * stride + x)];
        for (int column = 0; column < width; ++column) {
            const int sx = x + column + wholeX;
            int value = sample(sx, sy);
            if (halfX && halfY) {
                value = (value + sample(sx + 1, sy) + sample(sx, sy + 1) + sample(sx + 1, sy + 1) + 2) >> 2;
            } else if (halfX) {
                value = (value + sample(sx + 1, sy) + 1) >> 1;
            } else if (halfY) {
                value = (value + sample(sx, sy + 1) + 1) >> 1;
            }
            out[column] = static_cast<std::uint8_t>(average ? (out[column] + value + 1) >> 1 : value);
        }
    }
}

}  // namespace

void toRgba(const VideoFrame& frame, std::span<std::uint8_t> rgba) {
    if (rgba.size() < static_cast<std::size_t>(frame.width) * static_cast<std::size_t>(frame.height) * 4) {
        throw core::FormatError("Zielbild zu klein");
    }
    const auto chromaStride = static_cast<std::size_t>(frame.stride / 2);
    std::size_t out = 0;
    for (int row = 0; row < frame.height; ++row) {
        const auto* luma = &frame.y[static_cast<std::size_t>(row * frame.stride)];
        // Halbbild-Material: die Farbzeilen gehören abwechselnd zum oberen und unteren Halbbild.
        const auto chromaRow = static_cast<std::size_t>(((row >> 2) << 1) | (row & 1));
        const auto* cb = &frame.cb[chromaRow * chromaStride];
        const auto* cr = &frame.cr[chromaRow * chromaStride];
        for (int column = 0; column < frame.width; ++column) {
            const int c = 298 * (luma[column] - 16);
            const int d = cb[column / 2] - 128;
            const int e = cr[column / 2] - 128;
            rgba[out++] = clampByte((c + 409 * e + 128) >> 8);
            rgba[out++] = clampByte((c - 100 * d - 208 * e + 128) >> 8);
            rgba[out++] = clampByte((c + 516 * d + 128) >> 8);
            rgba[out++] = 255;
        }
    }
}

Mpeg2Decoder::Mpeg2Decoder(std::span<const std::uint8_t> stream) : stream_(stream) {
    for (;;) {
        const int code = nextStartCode();
        if (code < 0) {
            throw core::FormatError("Video ohne Sequenzkopf");
        }
        if (code == kSequenceStart) {
            sequenceHeader();
            break;
        }
    }
}

std::uint32_t Mpeg2Decoder::peek(int bits) const {
    std::uint64_t window = 0;
    const std::size_t byte = position_ >> 3;
    for (std::size_t i = 0; i < 5; ++i) {
        window = (window << 8) | (byte + i < stream_.size() ? stream_[byte + i] : 0U);
    }
    const int shift = 40 - static_cast<int>(position_ & 7) - bits;
    return static_cast<std::uint32_t>((window >> shift) & ((std::uint64_t{1} << bits) - 1));
}

std::uint32_t Mpeg2Decoder::get(int bits) {
    const std::uint32_t value = peek(bits);
    skip(bits);
    return value;
}

int Mpeg2Decoder::nextStartCode() {
    std::size_t byte = (position_ + 7) >> 3;
    while (byte + 3 < stream_.size()) {
        if (stream_[byte] == 0 && stream_[byte + 1] == 0 && stream_[byte + 2] == 1) {
            position_ = (byte + 4) * 8;
            return stream_[byte + 3];
        }
        ++byte;
    }
    position_ = stream_.size() * 8;
    return -1;
}

void Mpeg2Decoder::sequenceHeader() {
    const int width = static_cast<int>(get(12));
    const int height = static_cast<int>(get(12));
    skip(4);
    static constexpr std::array<float, 9> kRates{0.0F, 23.976F, 24.0F, 25.0F, 29.97F, 30.0F, 50.0F, 59.94F, 60.0F};
    const auto rate = get(4);
    rate_ = rate > 0 && rate < kRates.size() ? kRates[rate] : 25.0F;
    skip(18 + 1 + 10 + 1);
    intraMatrix_ = kDefaultIntra;
    interMatrix_.fill(16);
    for (auto* matrix : {&intraMatrix_, &interMatrix_}) {
        if (get(1) != 0) {
            for (std::size_t i = 0; i < 64; ++i) {
                (*matrix)[kZigZag[i]] = static_cast<std::uint8_t>(get(8));
            }
        }
    }
    if (width_ != 0) {
        return;  // wiederholter Kopf vor jeder Bildgruppe
    }
    if (width <= 0 || height <= 0 || width > kLargest || height > kLargest) {
        throw core::FormatError("unplausible Bildmaße im Video");
    }
    width_ = width;
    height_ = height;
    columns_ = (width + 15) / 16;
    rows_ = (height + 31) / 32 * 2;  // Halbbild-Material füllt eine gerade Zahl von Zeilen
    for (auto& frame : frames_) {
        frame.width = width;
        frame.height = height;
        frame.stride = columns_ * 16;
        const auto size = static_cast<std::size_t>(frame.stride) * static_cast<std::size_t>(rows_ * 16);
        frame.y.assign(size, 16);
        frame.cb.assign(size / 4, 128);
        frame.cr.assign(size / 4, 128);
    }
}

void Mpeg2Decoder::extension() {
    const auto id = get(4);
    if (id == 1) {  // sequence_extension
        skip(8 + 1);
        if (get(2) != 1) {
            throw core::FormatError("Video ist nicht 4:2:0");
        }
    } else if (id == 3) {  // quant_matrix_extension
        for (auto* matrix : {&intraMatrix_, &interMatrix_}) {
            if (get(1) != 0) {
                for (std::size_t i = 0; i < 64; ++i) {
                    (*matrix)[kZigZag[i]] = static_cast<std::uint8_t>(get(8));
                }
            }
        }
    } else if (id == 8) {  // picture_coding_extension
        for (auto& direction : fCode_) {
            for (auto& code : direction) {
                code = static_cast<int>(get(4));
            }
        }
        dcPrecision_ = static_cast<int>(get(2));
        if (get(2) != 3) {
            throw core::FormatError("Halbbild-Pictures werden nicht unterstützt");
        }
        skip(1);  // top_field_first
        framePredOnly_ = get(1) != 0;
        concealment_ = get(1) != 0;
        nonLinearScale_ = get(1) != 0;
        intraVlc_ = get(1) != 0;
        alternateScan_ = get(1) != 0;
    }
}

void Mpeg2Decoder::pictureHeader() {
    skip(10);  // temporal_reference
    type_ = static_cast<int>(get(3));
    if (type_ < kIPicture || type_ > kBPicture) {
        throw core::FormatError("unbekannter Bildtyp");
    }
}

const VideoFrame* Mpeg2Decoder::next() {
    for (;;) {
        const std::size_t before = position_;
        const int code = nextStartCode();
        const bool boundary = code < 0 || code == kPictureStart || code == kSequenceStart || code == 0xB8 ||
                              code == 0xB7;
        if (decoding_ && boundary) {
            position_ = code < 0 ? position_ : before;  // beim nächsten Aufruf noch einmal lesen
            decoding_ = false;
            if (type_ == kBPicture) {
                return &frames_[static_cast<std::size_t>(current_)];
            }
            // Ein neues Referenzbild: Jetzt ist das vorige an der Reihe.
            const int spare = older_;
            older_ = newer_;
            newer_ = current_;
            current_ = spare;
            if (references_++ > 0) {
                return &frames_[static_cast<std::size_t>(older_)];
            }
            continue;
        }
        if (code < 0) {
            if (references_ > 0 && !flushed_) {
                flushed_ = true;
                return &frames_[static_cast<std::size_t>(newer_)];
            }
            return nullptr;
        }
        if (code == kSequenceStart) {
            sequenceHeader();
        } else if (code == kExtensionStart) {
            extension();
        } else if (code == kPictureStart) {
            pictureHeader();
            decoding_ = true;
        } else if (decoding_ && code >= kSliceFirst && code <= kSliceLast) {
            slice(code - kSliceFirst);
        }
    }
}

void Mpeg2Decoder::resetDc() { dc_.fill(1 << (dcPrecision_ + 7)); }

void Mpeg2Decoder::slice(int row) {
    const int code = static_cast<int>(get(5));
    scale_ = nonLinearScale_ ? kNonLinearScale[static_cast<std::size_t>(code)] : code * 2;
    while (get(1) != 0 && !exhausted()) {
        skip(8);
    }
    resetDc();
    resetVectors();
    previous_ = {};
    int address = row * columns_ - 1;
    bool first = true;
    do {
        int increment = 0;
        for (;;) {
            int length = 0;
            const int value = decode(tables().increment, peek(tables().increment.bits()), length);
            skip(length);
            if (value != kAddressEscape) {
                increment += value;
                break;
            }
            increment += 33;
        }
        if (address + increment >= columns_ * rows_) {
            throw core::FormatError("Makroblock außerhalb des Bilds");
        }
        for (int i = 1; i < increment && !first; ++i) {
            skipped(address + i);
        }
        address += increment;
        first = false;
        macroblock(address);
    } while (peek(23) != 0 && !exhausted());
}

void Mpeg2Decoder::skipped(int address) {
    resetDc();
    Motion motion = previous_;
    if (type_ == kPPicture) {
        resetVectors();
        motion = {};
        motion.forward = true;
    } else {
        // Wie der Vorgänger, aber immer als Vollbild-Vorhersage mit den gemerkten Vektoren.
        motion.field = false;
        motion.vector[0] = predictors_[0];
    }
    predict(motion, address % columns_, address / columns_);
}

int Mpeg2Decoder::motionComponent(int prediction, int fCode) {
    int length = 0;
    const int magnitude = decode(tables().motion, peek(tables().motion.bits()), length);
    skip(length);
    int delta = magnitude;
    if (magnitude != 0) {
        const bool negative = get(1) != 0;
        const int size = fCode - 1;
        if (size > 0) {
            delta = ((magnitude - 1) << size) + static_cast<int>(get(size)) + 1;
        }
        if (negative) {
            delta = -delta;
        }
    }
    const int limit = 16 << (fCode - 1);
    int vector = prediction + delta;
    if (vector < -limit) {
        vector += 2 * limit;
    } else if (vector >= limit) {
        vector -= 2 * limit;
    }
    return vector;
}

void Mpeg2Decoder::motionVectors(Motion& motion, int direction) {
    const auto s = static_cast<std::size_t>(direction);
    const int horizontal = fCode_[s][0];
    const int vertical = fCode_[s][1];
    if (horizontal < 1 || horizontal > 9 || vertical < 1 || vertical > 9) {
        throw core::FormatError("ungültiger f_code");
    }
    const int count = motion.field ? 2 : 1;
    for (int r = 0; r < count; ++r) {
        const auto i = static_cast<std::size_t>(r);
        if (motion.field) {
            motion.select[i][s] = static_cast<int>(get(1));
        }
        auto& predictor = predictors_[i][s];
        const int x = motionComponent(predictor[0], horizontal);
        // Halbbild-Vektoren zählen senkrecht in Halbbildzeilen, die Vorhersage in Vollbildzeilen.
        const int y = motionComponent(motion.field ? predictor[1] >> 1 : predictor[1], vertical);
        predictor = {x, motion.field ? y * 2 : y};
        motion.vector[i][s] = {x, y};
    }
    if (!motion.field) {
        predictors_[1][s] = predictors_[0][s];
    }
}

void Mpeg2Decoder::macroblock(int address) {
    const int column = address % columns_;
    const int row = address / columns_;
    const Vlc& typeTable =
        type_ == kIPicture ? tables().typeI : (type_ == kPPicture ? tables().typeP : tables().typeB);
    int length = 0;
    const int flags = decode(typeTable, peek(typeTable.bits()), length);
    skip(length);

    const bool intra = (flags & kIntra) != 0;
    Motion motion;
    motion.forward = (flags & kForward) != 0;
    motion.backward = (flags & kBackward) != 0;
    if ((motion.forward || motion.backward) && !framePredOnly_) {
        const auto kind = get(2);
        if (kind != 1 && kind != 2) {
            throw core::FormatError("Dual Prime wird nicht unterstützt");
        }
        motion.field = kind == 1;
    }
    bool fieldDct = false;
    if ((intra || (flags & kPattern) != 0) && !framePredOnly_) {
        fieldDct = get(1) != 0;
    }
    if ((flags & kQuant) != 0) {
        const int code = static_cast<int>(get(5));
        scale_ = nonLinearScale_ ? kNonLinearScale[static_cast<std::size_t>(code)] : code * 2;
    }
    if (motion.forward || (intra && concealment_)) {
        motionVectors(motion, 0);
    }
    if (motion.backward) {
        motionVectors(motion, 1);
    }
    if (intra && concealment_) {
        skip(1);
    }

    int pattern = 0;
    if (intra) {
        pattern = 63;
        if (!concealment_) {
            resetVectors();
        }
    } else {
        resetDc();
        if (type_ == kPPicture && !motion.forward) {
            resetVectors();
            motion = {};
            motion.forward = true;
        }
        if ((flags & kPattern) != 0) {
            pattern = decode(tables().pattern, peek(tables().pattern.bits()), length);
            skip(length);
        }
        predict(motion, column, row);
        previous_ = motion;
    }
    for (int i = 0; i < 6; ++i) {
        if ((pattern & (32 >> i)) != 0) {
            block(i, intra, column, row, fieldDct);
        }
    }
}

void Mpeg2Decoder::block(int index, bool intra, int column, int row, bool fieldDct) {
    const auto& scan = alternateScan_ ? kAlternate : kZigZag;
    const auto& matrix = intra ? intraMatrix_ : interMatrix_;
    std::array<int, 64> values{};
    int position = 0;
    int sum = 0;
    if (intra) {
        const bool luma = index < 4;
        const Vlc& sizes = luma ? tables().dcLuma : tables().dcChroma;
        int length = 0;
        const int size = decode(sizes, peek(sizes.bits()), length);
        skip(length);
        int difference = 0;
        if (size > 0) {
            difference = static_cast<int>(get(size));
            if (difference < (1 << (size - 1))) {
                difference -= (1 << size) - 1;
            }
        }
        int& predictor = dc_[static_cast<std::size_t>(luma ? 0 : index - 3)];
        predictor += difference;
        values[0] = predictor * (8 >> dcPrecision_);
        sum = values[0];
        position = 1;
    }
    const Vlc& codes = intra && intraVlc_ ? tables().coefficientsOne : tables().coefficientsZero;
    bool first = !intra;
    for (;;) {
        int run = 0;
        int level = 0;
        if (first && peek(1) != 0) {
            // Als erster Koeffizient eines Nicht-Intra-Blocks steht "1s" für (0, 1).
            skip(1);
            level = get(1) != 0 ? -1 : 1;
        } else {
            int length = 0;
            const int value = decode(codes, peek(codes.bits()), length);
            skip(length);
            if (value == kEndOfBlock) {
                break;
            }
            if (value == kEscape) {
                run = static_cast<int>(get(6));
                level = static_cast<int>(get(12));
                if (level >= 2048) {
                    level -= 4096;
                }
            } else {
                run = value / 64;
                level = get(1) != 0 ? -(value % 64) : value % 64;
            }
        }
        first = false;
        position += run;
        if (position > 63) {
            throw core::FormatError("zu viele Koeffizienten");
        }
        const std::size_t at = scan[static_cast<std::size_t>(position++)];
        const int weighted = intra ? 2 * level : 2 * level + (level > 0 ? 1 : -1);
        const int value = std::clamp(weighted * matrix[at] * scale_ / 32, -2048, 2047);
        values[at] = value;
        sum += value;
    }
    if ((sum & 1) == 0) {
        values[63] ^= 1;  // Fehlanpassung der Transformation begrenzen
    }
    inverseDct(values);

    auto& frame = frames_[static_cast<std::size_t>(current_)];
    std::vector<std::uint8_t>* plane = &frame.y;
    int stride = frame.stride;
    int x = column * 16 + (index & 1) * 8;
    int y = row * 16;
    int step = 1;
    if (index < 4) {
        if (fieldDct) {
            y += index >> 1;
            step = 2;
        } else {
            y += (index >> 1) * 8;
        }
    } else {
        plane = index == 4 ? &frame.cb : &frame.cr;
        stride /= 2;
        x = column * 8;
        y = row * 8;
    }
    for (int line = 0; line < 8; ++line) {
        auto* out = &(*plane)[static_cast<std::size_t>((y + line * step) * stride + x)];
        for (int i = 0; i < 8; ++i) {
            const int value = values[static_cast<std::size_t>(line * 8 + i)];
            out[i] = clampByte(intra ? value : out[i] + value);
        }
    }
}

void Mpeg2Decoder::predict(const Motion& motion, int column, int row) {
    auto& target = frames_[static_cast<std::size_t>(current_)];
    const int stride = target.stride;
    const int height = rows_ * 16;
    bool average = false;
    for (int direction = 0; direction < 2; ++direction) {
        if (direction == 0 ? !motion.forward : !motion.backward) {
            continue;
        }
        // Ein P-Bild greift auf das jüngste Referenzbild zu, ein B-Bild auf beide.
        const int from = type_ == kPPicture ? newer_ : (direction == 0 ? older_ : newer_);
        const auto& source = frames_[static_cast<std::size_t>(from)];
        const auto s = static_cast<std::size_t>(direction);
        const int parts = motion.field ? 2 : 1;
        for (int part = 0; part < parts; ++part) {
            const auto r = static_cast<std::size_t>(part);
            const int vectorX = motion.vector[r][s][0];
            const int vectorY = motion.vector[r][s][1];
            const int sourceField = motion.field ? motion.select[r][s] : 0;
            const int targetField = motion.field ? part : 0;
            const int step = motion.field ? 2 : 1;
            copyBlock(source.y, target.y, stride, height, column * 16, row * 16 / step, 16, 16 / step, vectorX,
                      vectorY, sourceField, targetField, step, average);
            for (const auto plane : {&VideoFrame::cb, &VideoFrame::cr}) {
                copyBlock(source.*plane, target.*plane, stride / 2, height / 2, column * 8, row * 8 / step, 8,
                          8 / step, vectorX / 2, vectorY / 2, sourceField, targetField, step, average);
            }
        }
        average = true;
    }
}

}  // namespace garfield::formats

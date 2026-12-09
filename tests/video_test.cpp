#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "core/error.h"
#include "fixtures.h"
#include "formats/mpeg2.h"
#include "formats/mpeg2_tables.h"
#include "formats/pss.h"
#include "game/language.h"
#include "test_framework.h"

using garfield::core::FormatError;
namespace formats = garfield::formats;

namespace {

// Schreibt Bitfolgen, höchstwertiges Bit zuerst.
class Bits {
public:
    Bits& put(std::uint32_t value, int count) {
        for (int i = count - 1; i >= 0; --i) {
            if (used_ == 0) {
                bytes_.push_back(0);
            }
            bytes_.back() |= static_cast<std::uint8_t>(((value >> i) & 1U) << (7 - used_));
            used_ = (used_ + 1) % 8;
        }
        return *this;
    }
    Bits& put(std::string_view bits) {
        for (const char bit : bits) {
            put(bit == '1' ? 1U : 0U, 1);
        }
        return *this;
    }
    Bits& start(std::uint8_t code) {
        used_ = 0;
        bytes_.insert(bytes_.end(), {0, 0, 1, code});
        return *this;
    }
    const std::vector<std::uint8_t>& bytes() const { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
    int used_ = 0;
};

// Ein 16x16-Bild aus einem einzigen Intra-Makroblock: Die Helligkeit weicht um 8 vom Anfangswert ab.
std::vector<std::uint8_t> onePicture() {
    Bits bits;
    bits.start(0xB3).put(16, 12).put(16, 12).put(1, 4).put(3, 4).put(1000, 18).put(1, 1).put(100, 10).put(0, 3);
    bits.start(0x00).put(0, 10).put(1, 3).put(0xFFFF, 16).put(0, 1);  // I-Bild
    // picture_coding_extension: Vollbild, nur Vollbild-Vorhersage und -Transformation.
    bits.start(0xB5).put(8, 4).put(0xFFFF, 16).put(0, 2).put(3, 2).put(0, 1).put(1, 1).put(0, 4).put(0, 4);
    bits.start(0x01).put(1, 5).put(0, 1);
    bits.put("1").put("1");                      // nächster Makroblock, Intra
    bits.put("110").put(8, 4).put("10");         // erster Block: Gleichanteil +8, Ende
    bits.put("100").put("10").put("100").put("10").put("100").put("10");
    bits.put("00").put("10").put("00").put("10");
    bits.start(0xB7);
    return bits.bytes();
}

void putPacket(fixtures::Bytes& out, std::uint8_t code, const fixtures::Bytes& payload) {
    for (const int value : {0, 0, 1, static_cast<int>(code)}) {
        out.push_back(static_cast<std::byte>(value));
    }
    const std::size_t length = payload.size() + 3;
    out.push_back(static_cast<std::byte>(length >> 8));
    out.push_back(static_cast<std::byte>(length & 0xFF));
    for (const int value : {0x80, 0, 0}) {
        out.push_back(static_cast<std::byte>(value));
    }
    out.insert(out.end(), payload.begin(), payload.end());
}

// Tonpaket: vier Bytes Vorspann (das letzte ist die Spur), Kopf und ein Block je Kanal.
fixtures::Bytes audioPacket(std::uint8_t track, std::int16_t first) {
    fixtures::Bytes out{std::byte{0xFF}, std::byte{0xA0}, std::byte{0}, std::byte{track}};
    fixtures::putText(out, "SShd");
    for (const std::uint32_t value : {24U, 1U, 48000U, 2U, 4U, 0U, 0U}) {
        fixtures::put(out, value);
    }
    fixtures::putText(out, "SSbd");
    fixtures::put(out, std::uint32_t{8});
    for (int i = 0; i < 4; ++i) {
        fixtures::put(out, static_cast<std::int16_t>(first + i));
    }
    return out;
}

}  // namespace

TEST_CASE(video_codes_never_overlap) {
    CHECK(formats::mpeg2::tables().coefficientsOne.bits() > 0);
    CHECK_THROWS(formats::mpeg2::Vlc({{"1", 1}, {"10", 2}}), FormatError);
}

TEST_CASE(intra_picture_decodes_to_its_brightness) {
    const auto stream = onePicture();
    formats::Mpeg2Decoder decoder(stream);
    CHECK(decoder.width() == 16);
    CHECK(decoder.height() == 16);
    CHECK_NEAR(decoder.framesPerSecond(), 25.0F);
    const auto* frame = decoder.next();
    CHECK(frame != nullptr);
    if (!frame) {
        return;
    }
    CHECK(frame->y[0] == 136);
    CHECK(frame->y[static_cast<std::size_t>(15 * frame->stride + 15)] == 136);
    CHECK(frame->cb[0] == 128);
    std::vector<std::uint8_t> rgba(16 * 16 * 4);
    formats::toRgba(*frame, rgba);
    CHECK(rgba[0] == 140);
    CHECK(rgba[1] == 140);
    CHECK(rgba[3] == 255);
    CHECK(decoder.next() == nullptr);
}

TEST_CASE(video_file_separates_picture_and_language_tracks) {
    fixtures::Bytes file;
    for (const int value : {0, 0, 1, 0xBA, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xF8}) {
        file.push_back(static_cast<std::byte>(value));
    }
    putPacket(file, 0xE0, fixtures::bytesOf("picture"));
    putPacket(file, 0xBD, audioPacket(0, 100));
    putPacket(file, 0xBD, audioPacket(2, 200));
    const auto german = formats::demuxPss(file, 2);
    CHECK(german.video.size() == 7);
    CHECK(german.tracks == 2);
    CHECK(german.sampleRate == 48000);
    CHECK(german.channels == 2);
    // Blockweise Kanäle werden abwechselnd: links, rechts, links, rechts.
    CHECK((german.samples == std::vector<std::int16_t>{200, 202, 201, 203}));
    // Fehlt die Spur, gilt die erste.
    CHECK(formats::demuxPss(file, 5).samples.front() == 100);
    CHECK_THROWS(formats::demuxPss(fixtures::bytesOf("nothing here"), 0), FormatError);
}

TEST_CASE(video_tracks_follow_the_programs_language_order) {
    using garfield::game::Language;
    CHECK(garfield::game::videoTrack(Language::English) == 0);
    CHECK(garfield::game::videoTrack(Language::French) == 1);
    CHECK(garfield::game::videoTrack(Language::German) == 2);
    CHECK(garfield::game::videoTrack(Language::Italian) == 3);
    CHECK(garfield::game::videoTrack(Language::Spanish) == 4);
}

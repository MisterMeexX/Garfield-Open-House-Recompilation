#include <array>
#include <string>
#include <utility>
#include <vector>

#include "core/error.h"
#include "fixtures.h"
#include "formats/pak_archive.h"
#include "formats/rw_animation.h"
#include "formats/rw_clump.h"
#include "formats/vag.h"
#include "test_framework.h"
#include "world/character.h"
#include "world/figure_animator.h"

using garfield::core::Vec3;
using namespace garfield::world;
using fixtures::Bytes;
using fixtures::chunk;
using fixtures::put;

namespace {

// Skelett aus Wurzel (Knochen 0) und einem Kind (Knochen 1).
Bytes hierarchy() {
    Bytes data;
    for (const std::uint32_t v : {0x100U, 1000U, 2U, 0U, 36U, 1000U, 0U, 0U, 1001U, 1U, 1U}) {
        put(data, v);
    }
    return chunk(0x03, chunk(0x11E, data));
}

// Die ersten beiden Ecken hängen am Knochen 0, die dritte am Knochen 1; Bindematrizen sind Einheit.
Bytes skin() {
    Bytes data;
    for (const int v : {2, 2, 1, 0, 0, 1}) {  // Knochen, benutzt, Gewichte, frei, benutzte Knochen
        put(data, static_cast<std::uint8_t>(v));
    }
    for (const int bone : {0, 0, 1}) {
        for (const int v : {bone, 0, 0, 0}) {
            put(data, static_cast<std::uint8_t>(v));
        }
    }
    for (int vertex = 0; vertex < 3; ++vertex) {
        for (const float w : {1.F, 0.F, 0.F, 0.F}) {
            put(data, w);
        }
    }
    for (int bone = 0; bone < 2; ++bone) {
        for (const float v : {1.F, 0.F, 0.F, 0.F, 0.F, 1.F, 0.F, 0.F, 0.F, 0.F, 1.F, 0.F, 0.F, 0.F, 0.F, 0.F}) {
            put(data, v);
        }
    }
    return chunk(0x03, chunk(0x116, data));
}

// Eine Sekunde, in der Knochen 1 um 4 nach oben wandert.
Bytes animation(std::uint32_t lastPrevious = 36) {
    Bytes data;
    for (const std::uint32_t v : {0x100U, 1U, 4U, 0U}) {
        put(data, v);
    }
    put(data, 1.0F);
    const auto key = [&data](float time, float y, std::uint32_t previous) {
        for (const float v : {time, 0.F, 0.F, 0.F, 1.F, 0.F, y, 0.F}) {
            put(data, v);
        }
        put(data, previous);
    };
    key(0.F, 0.F, 0);
    key(0.F, 0.F, 0);
    key(1.F, 0.F, 0);
    key(1.F, 4.F, lastPrevious);
    return chunk(0x1B, data);
}

Bytes figureFile() {
    return fixtures::join({fixtures::rwModel(0xFFFFFFFF, 2, 10.F, hierarchy(), skin()), animation()});
}

}  // namespace

TEST_CASE(skeleton_skin_and_animation_are_read) {
    std::pmr::monotonic_buffer_resource memory;
    const auto file = figureFile();
    const auto clumps = garfield::formats::parseRwClumps(file, &memory);

    CHECK(clumps[0].boneParents.size() == 2);
    CHECK(clumps[0].boneParents[0] == -1);
    CHECK(clumps[0].boneParents[1] == 0);
    CHECK(clumps[0].geometries[0].skin.size() == 3);
    CHECK(clumps[0].geometries[0].skin[2].bones[0] == 1);

    const auto parsed = garfield::formats::parseRwAnimation(file, 2, &memory);
    CHECK_NEAR(parsed.duration, 1.F);
    CHECK(parsed.tracks[0].size() == 2);
    CHECK(parsed.tracks[1].size() == 2);
    CHECK_NEAR(parsed.tracks[1][1].translation.y, 4.F);

    CHECK_THROWS(garfield::formats::parseRwAnimation(animation(3 * 36), 2, &memory), garfield::core::FormatError);
}

TEST_CASE(figure_follows_its_bones_between_key_frames) {
    std::vector<std::pair<std::string, Bytes>> files;
    for (std::size_t i = 0; i < kClipCount; ++i) {
        files.emplace_back(std::string(clipFile(static_cast<Clip>(i))), figureFile());
    }
    const auto archive = garfield::formats::PakArchive::fromBytes(fixtures::pak(files));
    const auto character = Character::load(archive);

    const auto halfway = character->pose(Clip::Walk, 0.5F);
    CHECK(halfway.size() == 1);
    // Die Ecken stehen in Dateireihenfolge 1, 0, 2 der Dreiecksdaten; gesucht ist die höchste.
    float top = 0.F;
    for (const auto& vertex : halfway[0].vertices) {
        top = std::max(top, vertex.y);
    }
    CHECK_NEAR(top, 12.F);
    CHECK_NEAR(character->duration(Clip::Run), 1.F);
}

TEST_CASE(animator_picks_the_movement_and_keeps_its_time_in_range) {
    std::array<float, kClipCount> durations{};
    durations.fill(1.0F);
    FigureAnimator animator(durations);

    animator.update({false, 0.F, true, 3000.F}, 0.5F);
    animator.update({false, 0.F, true, 3000.F}, 0.75F);
    CHECK(animator.clip() == Clip::Walk);
    CHECK_NEAR(animator.time(), 0.75F);

    animator.update({false, 0.F, true, 6000.F}, 0.1F);
    CHECK(animator.clip() == Clip::Run);
    animator.update({false, 0.F, false, 6000.F}, 0.05F);
    CHECK(animator.clip() == Clip::Run);  // eine kurze Lücke ist noch kein Sprung
    animator.update({false, 0.F, false, 0.F}, 0.2F);
    animator.update({false, 0.F, false, 0.F}, 5.F);
    CHECK(animator.clip() == Clip::Jump);
    CHECK_NEAR(animator.time(), 1.F);  // bleibt am Ende stehen

    animator.update({true, -1.F, false, 0.F}, 0.1F);
    CHECK(animator.clip() == Clip::ClimbDown);

    animator.playDoor();
    animator.update({}, 0.1F);
    CHECK(animator.clip() == Clip::Door);
    animator.update({}, 1.5F);
    CHECK(animator.clip() == Clip::Idle);
}

TEST_CASE(vag_blocks_are_decoded_low_nibble_first) {
    Bytes file = fixtures::bytesOf("VAGp");
    const auto bigEndian = [&file](std::uint32_t value) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            put(file, static_cast<std::uint8_t>(value >> shift));
        }
    };
    for (const std::uint32_t v : {4U, 0U, 32U, 22050U}) {  // Version, frei, Länge, Rate
        bigEndian(v);
    }
    file.resize(48);
    const auto block = [&file](int predictor, int flags, int first) {
        put(file, static_cast<std::uint8_t>(predictor));
        put(file, static_cast<std::uint8_t>(flags));
        put(file, static_cast<std::uint8_t>(first));
        file.resize(file.size() + 13);
    };
    block(0x00, 0, 0xF1);  // Filter 0, keine Verschiebung: 1 und -1
    block(0x00, 7, 0x11);  // Abschlussblock ohne Ton

    const auto sound = garfield::formats::decodeVag(file);
    CHECK(sound.sampleRate == 22050);
    CHECK(sound.samples.size() == 28);
    CHECK(sound.samples[0] == 4096);
    CHECK(sound.samples[1] == -4096);
    CHECK_THROWS(garfield::formats::decodeVag(fixtures::bytesOf("RIFF")), garfield::core::FormatError);
}

#include "formats/pss.h"

#include <algorithm>
#include <cstring>
#include <map>

#include "core/byte_reader.h"
#include "core/error.h"

namespace garfield::formats {
namespace {

constexpr std::uint8_t kPackHeader = 0xBA;
constexpr std::uint8_t kEnd = 0xB9;
constexpr std::uint8_t kPrivate = 0xBD;  // trägt den Ton
constexpr std::uint8_t kVideo = 0xE0;
constexpr std::size_t kAudioPrefix = 4;  // vor jedem Tonpaket; das letzte Byte ist die Spur
constexpr std::uint32_t kPcm16 = 1;

std::uint8_t at(std::span<const std::byte> data, std::size_t index) {
    return std::to_integer<std::uint8_t>(data[index]);
}

// Jede Tonspur beginnt mit "SShd" (Format) und "SSbd" (Länge), dann folgen die Abtastwerte in
// Blöcken, die sich zwischen den Kanälen abwechseln.
void decodeAudio(std::span<const std::byte> raw, PssStreams& result) {
    core::ByteReader reader(raw);
    if (raw.size() < 40 || std::memcmp(reader.bytes(4).data(), "SShd", 4) != 0) {
        return;
    }
    const auto headSize = reader.read<std::uint32_t>();
    core::ByteReader head(reader.bytes(headSize));
    const auto format = head.read<std::uint32_t>();
    result.sampleRate = head.read<std::uint32_t>();
    const auto channels = head.read<std::uint32_t>();
    const auto interleave = head.read<std::uint32_t>();
    if (format != kPcm16 || channels < 1 || channels > 2 || interleave < 2 || interleave % 2 != 0) {
        throw core::FormatError("unbekanntes Tonformat im Video");
    }
    result.channels = static_cast<std::uint16_t>(channels);
    if (std::memcmp(reader.bytes(4).data(), "SSbd", 4) != 0) {
        throw core::FormatError("Tonspur ohne SSbd");
    }
    const std::size_t size = std::min<std::size_t>(reader.read<std::uint32_t>(), reader.remaining());
    const auto body = reader.bytes(size);

    const std::size_t group = static_cast<std::size_t>(interleave) * channels;
    const std::size_t groups = body.size() / group;
    const std::size_t perChannel = interleave / 2;
    result.samples.resize(groups * perChannel * channels);
    for (std::size_t g = 0; g < groups; ++g) {
        for (std::size_t c = 0; c < channels; ++c) {
            const auto* source = body.data() + g * group + c * interleave;
            for (std::size_t i = 0; i < perChannel; ++i) {
                std::int16_t sample = 0;
                std::memcpy(&sample, source + i * 2, sizeof(sample));
                result.samples[(g * perChannel + i) * channels + c] = sample;
            }
        }
    }
}

}  // namespace

PssStreams demuxPss(std::span<const std::byte> file, int track) {
    PssStreams result;
    std::map<std::uint8_t, std::vector<std::byte>> audio;
    std::size_t position = 0;
    while (position + 4 <= file.size()) {
        if (at(file, position) != 0 || at(file, position + 1) != 0 || at(file, position + 2) != 1) {
            ++position;
            continue;
        }
        const std::uint8_t code = at(file, position + 3);
        if (code == kEnd) {
            position += 4;
            continue;
        }
        if (code == kPackHeader) {
            if (position + 14 > file.size()) {
                break;
            }
            position += 14 + (at(file, position + 13) & 7U);
            continue;
        }
        if (position + 6 > file.size()) {
            break;
        }
        const std::size_t length = (static_cast<std::size_t>(at(file, position + 4)) << 8) | at(file, position + 5);
        const auto packet = file.subspan(position + 6, std::min(length, file.size() - position - 6));
        position += 6 + length;
        // PES-Paket: zwei Kennbytes, Länge des restlichen Kopfs, dann die Nutzdaten.
        if ((code != kVideo && code != kPrivate) || packet.size() < 3) {
            continue;
        }
        const std::size_t start = 3 + at(packet, 2);
        if (start >= packet.size()) {
            continue;
        }
        const auto payload = packet.subspan(start);
        if (code == kVideo) {
            const auto* bytes = reinterpret_cast<const std::uint8_t*>(payload.data());
            result.video.insert(result.video.end(), bytes, bytes + payload.size());
        } else if (payload.size() > kAudioPrefix) {
            auto& stream = audio[at(payload, 3)];
            stream.insert(stream.end(), payload.begin() + kAudioPrefix, payload.end());
        }
    }
    if (result.video.empty()) {
        throw core::FormatError("Video ohne Bildspur");
    }
    result.tracks = static_cast<int>(audio.size());
    if (!audio.empty()) {
        auto chosen = audio.find(static_cast<std::uint8_t>(track));
        decodeAudio(chosen != audio.end() ? chosen->second : audio.begin()->second, result);
    }
    return result;
}

}  // namespace garfield::formats

#pragma once

// Spielt ein Video der Disc ab: liefert das jeweils fällige Bild; den Ton gibt die Tonausgabe wieder.

#include <filesystem>
#include <memory>
#include <memory_resource>

#include "formats/mpeg2.h"
#include "formats/pss.h"
#include "formats/rw_texture.h"

namespace garfield::platform {

class VideoPlayer {
public:
    // nullptr, wenn die Datei fehlt oder nicht lesbar ist; das Spiel läuft dann ohne sie weiter.
    static std::unique_ptr<VideoPlayer> open(const std::filesystem::path& file, int track);

    const formats::PssStreams& streams() const { return streams_; }
    const formats::RwTexture& picture() const { return picture_; }
    // Breite zu Höhe der Anzeige; die Videos sind für 4:3 gemacht, nicht für quadratische Punkte.
    static constexpr float kAspect = 4.0F / 3.0F;

    // Schreibt die Zeit fort; wahr, wenn sich das Bild geändert hat.
    bool advance(float seconds);
    bool finished() const { return finished_; }

private:
    explicit VideoPlayer(formats::PssStreams streams);
    bool decodeFrame();

    formats::PssStreams streams_;
    formats::Mpeg2Decoder decoder_;
    std::pmr::monotonic_buffer_resource memory_;
    formats::RwTexture picture_;
    float elapsed_ = 0.0F;
    int shown_ = 0;
    bool finished_ = false;
};

}  // namespace garfield::platform

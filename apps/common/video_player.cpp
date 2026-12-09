#include "video_player.h"

#include <cstdio>
#include <exception>
#include <span>
#include <utility>

#include "core/file.h"

namespace garfield::platform {

VideoPlayer::VideoPlayer(formats::PssStreams streams)
    : streams_(std::move(streams)), decoder_(streams_.video), picture_(&memory_) {
    picture_.addressU = formats::RwAddressMode::Clamp;
    picture_.addressV = formats::RwAddressMode::Clamp;
    auto& level = picture_.levels.emplace_back(&memory_);
    level.width = static_cast<std::uint32_t>(decoder_.width());
    level.height = static_cast<std::uint32_t>(decoder_.height());
    level.pixels.assign(static_cast<std::size_t>(level.width) * level.height, 0xFF000000U);
}

std::unique_ptr<VideoPlayer> VideoPlayer::open(const std::filesystem::path& file, int track) {
    std::error_code ignored;
    if (!std::filesystem::exists(file, ignored)) {
        return nullptr;
    }
    try {
        std::unique_ptr<VideoPlayer> player(new VideoPlayer(formats::demuxPss(core::readFile(file), track)));
        if (!player->decodeFrame()) {
            return nullptr;
        }
        return player;
    } catch (const std::exception& error) {
        std::printf("Video: %s\n", error.what());
        return nullptr;
    }
}

bool VideoPlayer::decodeFrame() {
    try {
        const auto* frame = decoder_.next();
        if (!frame) {
            return false;
        }
        auto& pixels = picture_.levels.front().pixels;
        formats::toRgba(*frame, {reinterpret_cast<std::uint8_t*>(pixels.data()), pixels.size() * 4});
    } catch (const std::exception& error) {
        std::printf("Video: %s\n", error.what());
        return false;
    }
    ++shown_;
    return true;
}

bool VideoPlayer::advance(float seconds) {
    if (finished_) {
        return false;
    }
    elapsed_ += seconds;
    const int due = 1 + static_cast<int>(elapsed_ * decoder_.framesPerSecond());
    bool changed = false;
    while (shown_ < due) {
        if (!decodeFrame()) {
            finished_ = true;
            break;
        }
        changed = true;
    }
    return changed;
}

}  // namespace garfield::platform

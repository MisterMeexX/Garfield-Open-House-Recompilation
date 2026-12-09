#include "audio.h"

#include <cstdio>
#include <exception>

#include "core/file.h"

namespace garfield::platform {
namespace {

constexpr float kMusicVolume = 0.6F;

}  // namespace

std::string_view musicOf(int level) {
    // Nach den Dateinamen zugeordnet; für Garage und Den gibt es keine eigene.
    switch (level) {
    case 2:
        return "BASE.VAG";
    case 3:
        return "GF.VAG";
    case 4:
        return "FF.VAG";
    case 5:
        return "ATTIC.VAG";
    case 11:
        return "GARDEN.VAG";
    case 13:
        return "GAMES.VAG";
    default:
        return {};
    }
}

Audio::Audio(std::filesystem::path directory) : directory_(std::move(directory)) {
    // Die Tonausgabe sucht das Gerät über COM; ohne Initialisierung schlägt das fehl.
    comInitialized_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    HRESULT result = XAudio2Create(&engine_);
    if (SUCCEEDED(result)) {
        result = engine_->CreateMasteringVoice(&master_);
    }
    if (FAILED(result)) {
        std::printf("Keine Tonausgabe verfügbar (0x%08lX)\n", static_cast<unsigned long>(result));
        engine_.Reset();
    }
}

Audio::~Audio() {
    for (Voice* voice : {&music_, &jingle_, &effect_, &speech_, &loop_, &video_}) {
        silence(*voice);
    }
    if (master_) {
        master_->DestroyVoice();
    }
    engine_.Reset();
    if (comInitialized_) {
        CoUninitialize();
    }
}

float Audio::volumeOf(const Voice& voice) const {
    return &voice == &music_ ? kMusicVolume * musicVolume_ : soundVolume_;
}

void Audio::start(Voice& voice, bool loop) {
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = voice.channels;
    format.nSamplesPerSec = voice.sound.sampleRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(voice.channels * 2);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (voice.sound.samples.empty() || FAILED(engine_->CreateSourceVoice(&voice.voice, &format))) {
        return;
    }
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = static_cast<UINT32>(voice.sound.samples.size() * 2);
    buffer.pAudioData = reinterpret_cast<const BYTE*>(voice.sound.samples.data());
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    buffer.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;
    voice.voice->SetVolume(volumeOf(voice));
    voice.voice->SubmitSourceBuffer(&buffer);
    voice.voice->Start();
}

void Audio::play(Voice& voice, const std::filesystem::path& file, bool loop) {
    if (!engine_) {
        return;
    }
    if (voice.voice) {
        voice.voice->DestroyVoice();  // wartet, bis der Puffer nicht mehr gelesen wird
        voice.voice = nullptr;
    }
    try {
        voice.sound = formats::decodeVag(core::readFile(directory_ / file));
    } catch (const std::exception& error) {
        std::printf("Ton fehlt: %s\n", error.what());
        return;
    }
    start(voice, loop);
}

void Audio::music(std::string_view name) {
    if (!name.empty() && name != current_) {
        current_ = name;
        play(music_, std::filesystem::path("MUSIC") / name, true);
    }
}

void Audio::stopMusic() {
    current_.clear();
    if (music_.voice) {
        music_.voice->DestroyVoice();
        music_.voice = nullptr;
    }
}

void Audio::jingle(std::string_view name) { play(jingle_, std::filesystem::path("MUSIC") / name, false); }

std::filesystem::path Audio::effectFile(int number) const {
    // Die Ordner SFX1 bis SFX9 teilen die Nummern unter sich auf.
    const std::string name = "SFX_" + std::to_string(number) + ".VAG";
    for (int folder = 1; folder <= 9; ++folder) {
        auto file = std::filesystem::path("SFX" + std::to_string(folder)) / name;
        std::error_code ignored;
        if (std::filesystem::exists(directory_ / file, ignored)) {
            return file;
        }
    }
    return {};
}

void Audio::effect(int number) {
    if (const auto file = effectFile(number); !file.empty()) {
        play(effect_, file, false);
    }
}

void Audio::silence(Voice& voice) {
    if (voice.voice) {
        voice.voice->DestroyVoice();  // wartet, bis der Puffer nicht mehr gelesen wird
        voice.voice = nullptr;
    }
}

void Audio::loop(int number) {
    if (looping_ == number) {
        return;
    }
    stopLoop();
    if (const auto file = effectFile(number); !file.empty()) {
        looping_ = number;
        play(loop_, file, true);
    }
}

void Audio::stopLoop() {
    looping_ = 0;
    silence(loop_);
}

void Audio::soundtrack(std::vector<std::int16_t> samples, std::uint32_t sampleRate, std::uint16_t channels) {
    stopSoundtrack();
    stopMusic();
    stopLoop();
    for (Voice* voice : {&jingle_, &effect_, &speech_}) {
        silence(*voice);
    }
    if (!engine_ || channels == 0 || sampleRate == 0) {
        return;
    }
    video_.sound.sampleRate = sampleRate;
    video_.sound.samples = std::move(samples);
    video_.channels = channels;
    start(video_, false);
}

void Audio::stopSoundtrack() {
    silence(video_);
    video_.sound.samples.clear();
}

void Audio::speak(formats::Sound sound) {
    if (!engine_) {
        return;
    }
    if (speech_.voice) {
        speech_.voice->DestroyVoice();
        speech_.voice = nullptr;
    }
    speech_.sound = std::move(sound);
    start(speech_, false);
}

void Audio::setVolumes(float music, float sound) {
    musicVolume_ = music;
    soundVolume_ = sound;
    for (const Voice* voice : {&music_, &jingle_, &effect_, &speech_, &loop_, &video_}) {
        if (voice->voice) {
            voice->voice->SetVolume(volumeOf(*voice));
        }
    }
}

void Audio::toggleMute() {
    muted_ = !muted_;
    if (master_) {
        master_->SetVolume(muted_ ? 0.0F : 1.0F);
    }
}

}  // namespace garfield::platform

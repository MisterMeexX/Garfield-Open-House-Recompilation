#pragma once

// Musik, Jingles, Effekte und Sprache über XAudio2. Ohne Tonausgabe bleibt alles still.

#include <windows.h>
#include <xaudio2.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <wrl/client.h>

#include "formats/vag.h"

namespace garfield::platform {

// Dateiname der Musik eines Levels; leer, wenn keine nach ihm benannt ist.
std::string_view musicOf(int level);

class Audio {
public:
    // `directory` ist DATA/AUDIO.
    explicit Audio(std::filesystem::path directory);
    ~Audio();

    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    // Spielt MUSIC/<name> in Schleife; derselbe Name läuft weiter, ein leerer ändert nichts.
    void music(std::string_view name);
    void stopMusic();
    void jingle(std::string_view name);  // einmal, über der Musik
    // Effekt DATA/AUDIO/SFXn/SFX_<number>.VAG, einmal.
    void effect(int number);
    // Spielt eine Sprachaufnahme; eine laufende wird abgebrochen.
    void speak(formats::Sound sound);
    // Effekt in Schleife (Staubsauger), bis stopLoop(); derselbe läuft weiter.
    void loop(int number);
    void stopLoop();
    // Tonspur eines Videos; `samples` wechselt die Kanäle ab. Alles andere verstummt solange.
    void soundtrack(std::vector<std::int16_t> samples, std::uint32_t sampleRate, std::uint16_t channels);
    void stopSoundtrack();
    void toggleMute();
    // Lautstärken von 0 bis 1.
    void setVolumes(float music, float sound);

private:
    struct Voice {
        IXAudio2SourceVoice* voice = nullptr;
        formats::Sound sound;  // muss leben, solange die Stimme spielt
        std::uint16_t channels = 1;
    };

    void play(Voice& voice, const std::filesystem::path& file, bool loop);
    void start(Voice& voice, bool loop);
    float volumeOf(const Voice& voice) const;
    static void silence(Voice& voice);
    std::filesystem::path effectFile(int number) const;

    std::filesystem::path directory_;
    Microsoft::WRL::ComPtr<IXAudio2> engine_;
    IXAudio2MasteringVoice* master_ = nullptr;
    Voice music_;
    Voice jingle_;
    Voice effect_;
    Voice speech_;
    Voice loop_;
    Voice video_;
    int looping_ = 0;
    float musicVolume_ = 1.0F;
    float soundVolume_ = 1.0F;
    std::string current_;
    bool muted_ = false;
    bool comInitialized_ = false;
};

}  // namespace garfield::platform

#pragma once
// D44: sound effects and background music (desktop). It only LISTENS: it subscribes to the core
// EventBus (game events) and to the view's UiBus (buttons), and plays what they announce. The rules
// never know that sound exists, and nothing waits for a sound.
//
// Files: assets/audio/*.ogg (tools/process_audio.py), volumes and throttles in assets/audio/audio.json.
// Mute: two host preferences, "pref_mute_music" and "pref_mute_sfx" (pause menu), read every frame.
// Throttle: several fruits loaded in the same tick (or within the throttle window, e.g. at x2) make
// one sound; the same holds for refills and bumps.
#include <map>
#include <string>

#include <raylib.h>

#include "core/controller/IGameHost.h"
#include "core/game/GameTypes.h"
#include "view/ResourceManager.h"
#include "view/UiEvents.h"

namespace farm::view {

class AudioView {
public:
    static constexpr const char* kMuteMusicPref = "pref_mute_music";
    static constexpr const char* kMuteSfxPref = "pref_mute_sfx";

    AudioView(ResourceManager& res, IGameHost& host);
    ~AudioView();
    AudioView(const AudioView&) = delete;
    AudioView& operator=(const AudioView&) = delete;

    // Loads every sound and starts the music; false (silent) if the audio device is not ready.
    bool load(std::string* error = nullptr);
    void onGame(const GameEvent& e);
    void onUi(UiEvent e);
    void update();  // every frame: streams the music, applies the mute switches

    // the sound a game / UI event plays ("" = none); also used by the unit test of the mapping
    static std::string soundFor(const GameEvent& e);
    static std::string soundFor(UiEvent e);
    // Offline check (no audio device needed): every file in audio.json decodes; fills name -> seconds.
    static bool verifyFiles(ResourceManager& res, std::map<std::string, double>& seconds, std::string* error);

private:
    void play(const std::string& name);
    ResourceManager& res_;
    IGameHost& host_;
    bool ready_ = false;
    struct Entry {
        Sound sound{};
        float volume = 1.f;
        double throttle = 0.0;  // min wall seconds between two plays
        double lastAt = -1e9;
        long long lastTick = -1;
    };
    std::map<std::string, Entry> sounds_;
    Music music_{};
    bool musicLoaded_ = false;
    float musicVolume_ = 0.2f;
    long long eventTick_ = -1;  // tick of the event being handled (same-tick throttle)
    long long propTick_ = -1;   // a prop was used in this tick: its own sound replaces the tap
};

} // namespace farm::view

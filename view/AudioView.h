#pragma once
// D44: sound effects and background music (desktop). It only LISTENS: it subscribes to the core
// EventBus (game events) and to the view's UiBus (buttons), and plays what they announce. The rules
// never know that sound exists, and nothing waits for a sound.
//
// Files: assets/audio/*.ogg (tools/process_audio.py), volumes and throttles in assets/audio/audio.json.
// Mute: two host preferences, "pref_mute_music" and "pref_mute_sfx" (pause menu), read every frame.
// Throttle: several fruits loaded in the same tick (or within the throttle window, e.g. at x2) make
// one sound; the same holds for refills and bumps.
//
// Step 5 (video): in Capture mode nothing is played. Every sound that WOULD play is logged as a cue
// (clock time, name, gain), the music's gain is logged every frame (mute switch), and writeMix()
// renders all of it into a WAV for the video. The clock is injected: the recorder and the renderer
// both use the frame clock (frame / 60 s), so the cue times are the video frame times.
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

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
    enum class Mode { Live, Capture };
    struct Cue {
        double t;
        std::string name;
        float gain;
    };

    AudioView(ResourceManager& res, IGameHost& host, Mode mode = Mode::Live);
    ~AudioView();
    AudioView(const AudioView&) = delete;
    AudioView& operator=(const AudioView&) = delete;

    void setClock(std::function<double()> clock) { clock_ = std::move(clock); }
    // Live: loads every sound and starts the music; false (silent) if the audio device is not ready.
    // Capture: reads audio.json only; the music "starts" at the current clock time.
    bool load(std::string* error = nullptr);
    void onGame(const GameEvent& e);
    void onUi(UiEvent e);
    void update();  // every frame: streams the music (Live) or logs its gain (Capture), applies the mutes

    // Capture: everything that would have been heard, mixed into a 44.1 kHz stereo 16-bit WAV.
    const std::vector<Cue>& cues() const { return cues_; }
    // withMusic = false: the sound effects only (a video edit lays one continuous music track under all cuts)
    bool writeMix(const std::string& wavPath, double seconds, std::string* error = nullptr, bool withMusic = true) const;

    // the sound a game / UI event plays ("" = none)
    static std::string soundFor(const GameEvent& e);
    static std::string soundFor(UiEvent e);
    // Offline check (no audio device needed): every file in audio.json decodes; fills name -> seconds.
    static bool verifyFiles(ResourceManager& res, std::map<std::string, double>& seconds, std::string* error);

private:
    void play(const std::string& name);
    double now() const { return clock_ ? clock_() : GetTime(); }
    ResourceManager& res_;
    IGameHost& host_;
    Mode mode_;
    std::function<double()> clock_;
    bool ready_ = false;
    struct Entry {
        Sound sound{};
        float volume = 1.f;
        double throttle = 0.0;  // min seconds between two plays
        double lastAt = -1e9;
        long long lastTick = -1;
    };
    std::map<std::string, Entry> sounds_;
    Music music_{};
    bool musicLoaded_ = false;
    std::string musicFile_;
    float musicVolume_ = 0.2f;
    long long eventTick_ = -1;  // tick of the event being handled (same-tick throttle)
    long long propTick_ = -1;   // a prop was used in this tick: its own sound replaces the tap
    // Capture
    std::vector<Cue> cues_;
    double musicStart_ = 0.0;
    std::vector<std::pair<double, float>> musicGain_;  // (time, gain) whenever it changes
};

} // namespace farm::view

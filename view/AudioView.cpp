#include "view/AudioView.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace farm::view {

AudioView::AudioView(ResourceManager& res, IGameHost& host, Mode mode) : res_(res), host_(host), mode_(mode) {}

AudioView::~AudioView() {
    if (!ready_ || mode_ != Mode::Live) return;
    for (auto& [name, e] : sounds_) UnloadSound(e.sound);
    if (musicLoaded_) UnloadMusicStream(music_);
}

bool AudioView::load(std::string* error) {
    if (mode_ == Mode::Live && !IsAudioDeviceReady()) {
        if (error) *error = "audio device not ready";
        return false;
    }
    std::ifstream in(res_.path("audio/audio.json"));
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.contains("sounds")) {
        if (error) *error = "cannot read audio/audio.json";
        return false;
    }
    for (const auto& [name, vol] : j["sounds"].items()) {
        Entry e;
        if (mode_ == Mode::Live) {
            const std::string path = res_.path("audio/" + name + ".ogg");
            e.sound = LoadSound(path.c_str());
            if (e.sound.frameCount == 0) {
                if (error) *error = "cannot load " + path;
                return false;
            }
        }
        e.volume = vol.get<float>();
        if (j.contains("throttle")) e.throttle = j["throttle"].value(name, 0.0);
        sounds_[name] = e;
    }
    if (j.contains("music")) {
        musicFile_ = j["music"].value("file", std::string());
        musicVolume_ = j["music"].value("volume", 0.2f);
        if (mode_ == Mode::Live) {
            const std::string path = res_.path("audio/" + musicFile_);
            music_ = LoadMusicStream(path.c_str());
            musicLoaded_ = music_.frameCount > 0;
            if (musicLoaded_) {
                music_.looping = true;
                PlayMusicStream(music_);
            }
        } else {
            musicLoaded_ = !musicFile_.empty();
            musicStart_ = now();
        }
    }
    ready_ = true;
    update();
    return true;
}

bool AudioView::verifyFiles(ResourceManager& res, std::map<std::string, double>& seconds, std::string* error) {
    std::ifstream in(res.path("audio/audio.json"));
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.contains("sounds")) {
        if (error) *error = "cannot read audio/audio.json";
        return false;
    }
    std::vector<std::string> files;
    for (const auto& [name, vol] : j["sounds"].items()) files.push_back(name + ".ogg");
    if (j.contains("music")) files.push_back(j["music"].value("file", std::string()));
    for (const std::string& f : files) {
        const std::string path = res.path("audio/" + f);
        Wave w = LoadWave(path.c_str());
        if (w.frameCount == 0 || w.sampleRate == 0) {
            if (error) *error = "cannot decode " + path;
            return false;
        }
        seconds[f.substr(0, f.size() - 4)] = static_cast<double>(w.frameCount) / w.sampleRate;
        UnloadWave(w);
    }
    return true;
}

void AudioView::update() {
    if (!ready_ || !musicLoaded_) return;
    const float gain = host_.flag(kMuteMusicPref) ? 0.f : musicVolume_;
    if (mode_ == Mode::Capture) {
        if (musicGain_.empty() || musicGain_.back().second != gain) musicGain_.push_back({now(), gain});
        return;
    }
    SetMusicVolume(music_, gain);
    UpdateMusicStream(music_);
}

std::string AudioView::soundFor(const GameEvent& e) {
    switch (e.type) {
        case EventType::Dispatched: return "car_tap";
        case EventType::Bumped: return e.c ? "" : "car_bump";  // a repeat tap keeps the running bounce: no new sound
        case EventType::FruitCollected: return "fruit_load";
        case EventType::StateChanged:
            return static_cast<VehicleState>(e.b) == VehicleState::Leaving ? "car_full_leave" : "";
        case EventType::RefillCommitted: return e.a > 0 ? "refill" : "";
        case EventType::PropUsed: return e.a == 0 ? "prop_ufo" : e.a == 1 ? "prop_claw" : "prop_shuffle";
        case EventType::TimerTick: return "timer_tick";
        case EventType::OutcomeChanged:
            if (static_cast<Outcome>(e.a) == Outcome::Win) return "win";
            if (static_cast<Outcome>(e.a) == Outcome::Fail)
                return static_cast<FailCause>(e.b) == FailCause::Timeout ? "fail_timeout" : "fail_deadlock";
            return "";  // back to Playing (revived)
        default: return "";
    }
}

std::string AudioView::soundFor(UiEvent e) {
    switch (e) {
        case UiEvent::Button: return "button";
        case UiEvent::SpeedX1: return "speed_x1";
        case UiEvent::SpeedX2: return "speed_x2";
    }
    return "";
}

void AudioView::onGame(const GameEvent& e) {
    eventTick_ = static_cast<long long>(e.tick);
    if (e.type == EventType::PropUsed) propTick_ = eventTick_;
    // the UFO's own dispatch is announced by the prop sound, not by a tap
    if (e.type == EventType::Dispatched && propTick_ == eventTick_) return;
    play(soundFor(e));
}

void AudioView::onUi(UiEvent e) {
    eventTick_ = -1;
    play(soundFor(e));
}

void AudioView::play(const std::string& name) {
    if (!ready_ || name.empty() || host_.flag(kMuteSfxPref)) return;
    auto it = sounds_.find(name);
    if (it == sounds_.end()) return;
    Entry& s = it->second;
    const double t = now();
    if (s.throttle > 0.0 && (t - s.lastAt < s.throttle || (eventTick_ >= 0 && eventTick_ == s.lastTick))) return;
    s.lastAt = t;
    s.lastTick = eventTick_;
    if (mode_ == Mode::Capture) {
        cues_.push_back({t, name, s.volume});
        return;
    }
    SetSoundVolume(s.sound, s.volume);
    PlaySound(s.sound);
}

namespace {
constexpr int kRate = 44100;
// a decoded file as interleaved float stereo at 44.1 kHz
std::vector<float> decode(const std::string& path) {
    Wave w = LoadWave(path.c_str());
    std::vector<float> out;
    if (w.frameCount == 0) return out;
    WaveFormat(&w, kRate, 32, 2);
    float* s = LoadWaveSamples(w);
    out.assign(s, s + static_cast<size_t>(w.frameCount) * 2);
    UnloadWaveSamples(s);
    UnloadWave(w);
    return out;
}
} // namespace

bool AudioView::writeMix(const std::string& wavPath, double seconds, std::string* error, bool withMusic) const {
    const size_t frames = static_cast<size_t>(std::ceil(seconds * kRate));
    std::vector<float> mix(frames * 2, 0.f);
    std::map<std::string, std::vector<float>> cache;
    // music: loops from musicStart_, gain follows the mute switch with a 20 ms ramp (no clicks)
    if (musicLoaded_ && withMusic) {
        const auto m = decode(res_.path("audio/" + musicFile_));
        if (m.empty()) {
            if (error) *error = "cannot decode the music";
            return false;
        }
        const size_t len = m.size() / 2;
        size_t k = 0;
        float g = musicGain_.empty() ? 0.f : musicGain_.front().second;
        const float step = 1.f / (0.02f * kRate);
        for (size_t i = static_cast<size_t>(std::max(0.0, musicStart_) * kRate); i < frames; ++i) {
            const double t = static_cast<double>(i) / kRate;
            while (k + 1 < musicGain_.size() && musicGain_[k + 1].first <= t) ++k;
            const float target = musicGain_.empty() ? 0.f : musicGain_[k].second;
            g += std::clamp(target - g, -step, step);
            const size_t src = (i - static_cast<size_t>(musicStart_ * kRate)) % len;
            mix[i * 2] += m[src * 2] * g;
            mix[i * 2 + 1] += m[src * 2 + 1] * g;
        }
    }
    for (const Cue& c : cues_) {
        auto it = cache.find(c.name);
        if (it == cache.end()) it = cache.emplace(c.name, decode(res_.path("audio/" + c.name + ".ogg"))).first;
        const auto& s = it->second;
        const size_t at = static_cast<size_t>(std::llround(c.t * kRate));
        for (size_t i = 0; i * 2 < s.size() && at + i < frames; ++i) {
            mix[(at + i) * 2] += s[i * 2] * c.gain;
            mix[(at + i) * 2 + 1] += s[i * 2 + 1] * c.gain;
        }
    }
    std::vector<short> pcm(mix.size());
    for (size_t i = 0; i < mix.size(); ++i) pcm[i] = static_cast<short>(std::lround(std::clamp(mix[i], -1.f, 1.f) * 32767.f));
    Wave out{static_cast<unsigned int>(frames), kRate, 16, 2, pcm.data()};
    if (!ExportWave(out, wavPath.c_str())) {
        if (error) *error = "cannot write " + wavPath;
        return false;
    }
    return true;
}

} // namespace farm::view

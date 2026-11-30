#include "view/AudioView.h"

#include <fstream>
#include <vector>

#include <nlohmann/json.hpp>

namespace farm::view {

AudioView::AudioView(ResourceManager& res, IGameHost& host) : res_(res), host_(host) {}

AudioView::~AudioView() {
    if (!ready_) return;
    for (auto& [name, e] : sounds_) UnloadSound(e.sound);
    if (musicLoaded_) UnloadMusicStream(music_);
}

bool AudioView::load(std::string* error) {
    if (!IsAudioDeviceReady()) {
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
        const std::string path = res_.path("audio/" + name + ".ogg");
        Entry e;
        e.sound = LoadSound(path.c_str());
        if (e.sound.frameCount == 0) {
            if (error) *error = "cannot load " + path;
            return false;
        }
        e.volume = vol.get<float>();
        if (j.contains("throttle")) e.throttle = j["throttle"].value(name, 0.0);
        sounds_[name] = e;
    }
    if (j.contains("music")) {
        const std::string path = res_.path("audio/" + j["music"].value("file", std::string()));
        music_ = LoadMusicStream(path.c_str());
        musicLoaded_ = music_.frameCount > 0;
        musicVolume_ = j["music"].value("volume", 0.2f);
        if (musicLoaded_) {
            music_.looping = true;
            PlayMusicStream(music_);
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
    SetMusicVolume(music_, host_.flag(kMuteMusicPref) ? 0.f : musicVolume_);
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
    const double now = GetTime();
    if (s.throttle > 0.0 && (now - s.lastAt < s.throttle || (eventTick_ >= 0 && eventTick_ == s.lastTick))) return;
    s.lastAt = now;
    s.lastTick = eventTick_;
    SetSoundVolume(s.sound, s.volume);
    PlaySound(s.sound);
}

} // namespace farm::view

#include "core/arbiter.hpp"
#include <algorithm>
#include <chrono>
#include <limits>
#include <stdexcept>

namespace keythock {
Arbiter::Arbiter(AudioSink& sink)
    : sink_(sink), random_(static_cast<std::minstd_rand::result_type>(
        std::chrono::steady_clock::now().time_since_epoch().count())) {}

void Arbiter::configure(Time delay, Time period, bool oldest_held) {
    if (delay <= 0 || period <= 0) throw std::invalid_argument("invalid repeat timing");
    reset(); delay_ = delay; period_ = period; oldest_held_ = oldest_held;
}
void Arbiter::enable_repeat(bool enabled) {
    if (repeat_enabled_ != enabled) { reset(); repeat_enabled_ = enabled; }
}
void Arbiter::play(Group g, Key key, Kind kind, const std::string& clip, float gain) {
    if (clip.empty()) return;
    Command command{g, key, kind, clip, ++generation_, random_volume_ ? gain : 1.f};
    state(g).voice = command;
    sink_.play(command);
}
void Arbiter::down(Group g, Key key, Binding binding, Time now) {
    auto& s = state(g);
    if (s.held.count(key)) return;
    const float gain = random_volume_ ? std::uniform_real_distribution<float>(0.5f, 1.f)(random_) : 1.f;
    auto& b = s.held.emplace(key, Held{std::move(binding), ++sequence_, gain}).first->second.binding;
    play(g, key, Kind::press, b.press, gain);
    if (!s.owner && b.repeat && repeat_enabled_) { s.owner = key; s.next = now + delay_; }
}
void Arbiter::wheel(Key key, const Binding& binding) {
    const float gain = random_volume_ ? std::uniform_real_distribution<float>(0.5f, 1.f)(random_) : 1.f;
    play(Group::mouse, key, Kind::wheel, binding.press, gain);
    play(Group::mouse, key, Kind::wheel, binding.release, gain);
}
void Arbiter::handoff(State& s, Time now) {
    s.owner.reset();
    if (!oldest_held_) return;
    auto earliest = std::numeric_limits<std::uint64_t>::max();
    for (const auto& entry : s.held) {
        if (entry.second.binding.repeat && entry.second.sequence < earliest) {
            earliest = entry.second.sequence; s.owner = entry.first;
        }
    }
    if (s.owner) s.next = now + delay_;
}
void Arbiter::up(Group g, Key key, Time now) {
    auto& s = state(g);
    auto it = s.held.find(key);
    if (it == s.held.end()) return;
    auto release = it->second.binding.release;
    const float gain = it->second.gain;
    s.held.erase(it);
    play(g, key, Kind::release, release, gain);
    if (s.owner && *s.owner == key) handoff(s, now);
}
void Arbiter::tick(Time now) {
    for (auto g : {Group::keyboard, Group::mouse}) {
        auto& s = state(g);
        if (!s.owner || s.repeat_suppressed || now < s.next) continue;
        auto key = *s.owner;
        if (!s.voice || (s.voice->key == key && s.voice->kind != Kind::release)) {
            const auto& held = s.held.at(key);
            const auto& b = held.binding;
            play(g, key, Kind::repeat, b.repeat_sound.empty() ? b.press : b.repeat_sound, held.gain);
        }
        s.next = now + (period_ - (now - s.next) % period_);
    }
}
void Arbiter::completed(Group g, std::uint64_t generation) {
    auto& v = state(g).voice;
    if (v && v->generation == generation) v.reset();
}
void Arbiter::remove_device(std::uintptr_t device, Time now) {
    for (auto g : {Group::keyboard, Group::mouse}) {
        auto& s = state(g);
        for (auto it = s.held.begin(); it != s.held.end();) {
            if (it->first.device == device) it = s.held.erase(it); else ++it;
        }
        if (s.voice && s.voice->key.device == device) { sink_.stop(g); s.voice.reset(); }
        if (s.owner && s.owner->device == device) handoff(s, now);
    }
}
void Arbiter::reset() {
    for (auto g : {Group::keyboard, Group::mouse}) reset(g);
}
void Arbiter::reset(Group g) { sink_.stop(g); state(g) = State{}; }
void Arbiter::suppress_repeat(Group g, bool value, Time now) {
    auto& s=state(g); if (s.repeat_suppressed==value) return;
    s.repeat_suppressed=value; if (!value && s.owner) s.next=now+delay_;
}
std::optional<Key> Arbiter::owner(Group g) const { return state(g).owner; }
std::optional<Time> Arbiter::deadline() const {
    std::optional<Time> result;
    for (const auto& s : states_) if (s.owner && !s.repeat_suppressed && (!result || s.next < *result)) result = s.next;
    return result;
}
}

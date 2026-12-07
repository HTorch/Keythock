#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <string>

namespace keythock {
using Time = std::int64_t; // monotonic microseconds
enum class Group { keyboard, mouse };
enum class Kind { press, release, repeat, wheel };
struct Key {
    std::uintptr_t device;
    unsigned code;
    bool operator<(const Key& rhs) const noexcept {
        return device < rhs.device || (device == rhs.device && code < rhs.code);
    }
    bool operator==(const Key& rhs) const noexcept { return device == rhs.device && code == rhs.code; }
};
struct Binding {
    std::string press, release, repeat_sound;
    bool repeat = true;
};
struct Command { Group group; Key key; Kind kind; std::string clip; std::uint64_t generation; float gain = 1.f; };
class AudioSink {
public:
    virtual ~AudioSink() = default;
    virtual void play(const Command&) = 0;
    virtual void stop(Group) = 0;
};
class Arbiter {
public:
    explicit Arbiter(AudioSink& sink);
    void configure(Time delay, Time period, bool oldest_held);
    void down(Group, Key, Binding, Time);
    void up(Group, Key, Time);
    void wheel(Key, const Binding&);
    void tick(Time);
    void completed(Group, std::uint64_t generation);
    void remove_device(std::uintptr_t, Time);
    void reset();
    void reset(Group);
    void suppress_repeat(Group, bool, Time);
    void randomize_volume(bool enabled) { random_volume_=enabled; }
    void enable_repeat(bool enabled);
    std::optional<Key> owner(Group) const;
    std::optional<Time> deadline() const;
private:
    struct Held { Binding binding; std::uint64_t sequence; float gain; };
    struct State {
        std::map<Key, Held> held;
        std::optional<Key> owner;
        std::optional<Command> voice;
        Time next = 0;
        bool repeat_suppressed = false;
    };
    State& state(Group g) { return states_[static_cast<unsigned>(g)]; }
    const State& state(Group g) const { return states_[static_cast<unsigned>(g)]; }
    void play(Group, Key, Kind, const std::string&, float gain);
    void handoff(State&, Time);
    AudioSink& sink_;
    std::array<State, 2> states_{};
    Time delay_ = 500000, period_ = 33333;
    bool oldest_held_ = true;
    bool random_volume_ = false;
    bool repeat_enabled_ = true;
    std::minstd_rand random_;
    std::uint64_t sequence_ = 0, generation_ = 0;
};
}

#include "audio/xaudio_sink.hpp"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>

using namespace keythock;

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed: " #condition << " at " << __LINE__ << '\n'; ++failures; } } while (false)

// Records voice operations in memory so the sink can be exercised without an audio device.
struct RecordedVoice {
    IXAudio2VoiceCallback* callback = nullptr;
    std::vector<XAUDIO2_BUFFER> queued;
    UINT64 samples_played = 0;
    float volume = 1.f;
    bool destroyed = false;
};

class RecordingOutput final : public VoiceOutput {
public:
    struct Submission { RecordedVoice* voice; const float* data; std::size_t frames; LPARAM context; };
    std::vector<Submission> submissions;
    std::vector<RecordedVoice*> voices;

    HRESULT create(IXAudio2SourceVoice** voice, IXAudio2VoiceCallback* callback) override {
        auto* recorded = new RecordedVoice;
        recorded->callback = callback;
        voices.push_back(recorded);
        *voice = reinterpret_cast<IXAudio2SourceVoice*>(recorded);
        return S_OK;
    }
    void destroy(IXAudio2SourceVoice* voice) override { get(voice).destroyed = true; }
    HRESULT stop(IXAudio2SourceVoice*) override { return S_OK; }
    HRESULT flush(IXAudio2SourceVoice* voice) override { get(voice).queued.clear(); return S_OK; }
    HRESULT submit(IXAudio2SourceVoice* voice, const XAUDIO2_BUFFER& buffer) override {
        auto& v = get(voice);
        v.queued.push_back(buffer);
        submissions.push_back({&v, reinterpret_cast<const float*>(buffer.pAudioData),
            buffer.AudioBytes / (2 * sizeof(float)), reinterpret_cast<LPARAM>(buffer.pContext)});
        return S_OK;
    }
    HRESULT start(IXAudio2SourceVoice*) override { return S_OK; }
    HRESULT set_volume(IXAudio2SourceVoice* voice, float volume) override { get(voice).volume = volume; return S_OK; }
    void state(IXAudio2SourceVoice* voice, XAUDIO2_VOICE_STATE& state, UINT32) const override {
        const auto& v = get(voice);
        state = {};
        state.BuffersQueued = static_cast<UINT32>(v.queued.size());
        state.SamplesPlayed = v.samples_played;
    }
    static RecordedVoice& get(IXAudio2SourceVoice* voice) { return *reinterpret_cast<RecordedVoice*>(voice); }
    std::vector<Submission> take() { auto result = std::move(submissions); submissions.clear(); return result; }
    void finish_all() { for (auto* v : voices) v->queued.clear(); }
    std::size_t live_voices() const {
        std::size_t count = 0;
        for (const auto* v : voices) if (!v->destroyed) ++count;
        return count;
    }
    ~RecordingOutput() override { for (auto* v : voices) delete v; }
};

static Command command(Group group, Kind kind, const std::string& clip, std::uint64_t generation) {
    return Command{group, Key{1, 1}, kind, clip, generation, 1.f};
}

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: keythock_audio_tests <default soundpack.json>\n"; return 2; }
    const auto bank = std::make_shared<const SoundBank>(SoundBank::native_skin(std::filesystem::u8path(argv[1])));
    const auto keyboard_a = bank->binding(Group::keyboard, "KeyA").press;
    const auto keyboard_space = bank->binding(Group::keyboard, "Space").press;
    const auto keyboard_shift = bank->binding(Group::keyboard, "ShiftLeft").press;
    const auto mouse_click = bank->binding(Group::mouse, "MouseLeft").press;
    CHECK(!keyboard_a.empty() && !keyboard_space.empty() && keyboard_a != keyboard_space && keyboard_space != keyboard_shift);
    const auto* clip_a = bank->clip(keyboard_a);
    const auto* clip_space = bank->clip(keyboard_space);
    CHECK(clip_a && clip_space && clip_a->data() != clip_space->data());

    struct Sink : AudioSink {
        void play(const Command&) override {}
        void stop(Group) override {}
    } silent;
    Arbiter core(silent);

    RecordingOutput output;
    XAudioSink sink;
    CHECK(sink.start(nullptr, output));
    CHECK(sink.set_bank(bank));
    sink.set_volume(Group::keyboard, 0.f);
    sink.set_volume(Group::mouse, 0.f);
    output.take();

    // Distinct keyboard samples start on separate voices and overlap.
    sink.play(command(Group::keyboard, Kind::press, keyboard_a, 1));
    sink.play(command(Group::keyboard, Kind::press, keyboard_space, 2));
    auto started = output.take();
    CHECK(started.size() == 2 && started[0].voice != started[1].voice);
    if (started.size() == 2) CHECK(started[0].data == clip_a->data() && started[1].data == clip_space->data());

    // The same sample retriggered during its onset does not restart.
    sink.play(command(Group::keyboard, Kind::press, keyboard_a, 3));
    CHECK(output.take().empty());

    // After the onset, the same sample restarts on its own voice.
    if (!started.empty()) started[0].voice->samples_played = sample_rate;
    sink.play(command(Group::keyboard, Kind::press, keyboard_a, 4));
    auto restarted = output.take();
    CHECK(restarted.size() == 1 && restarted[0].voice == started[0].voice);

    // Repeats wait while other key sounds are playing.
    sink.play(command(Group::keyboard, Kind::repeat, keyboard_shift, 5));
    CHECK(output.take().empty());

    // Fill the pool with distinct samples and confirm a further distinct sound is dropped.
    output.finish_all();
    sink.stop(Group::keyboard);
    output.take();
    std::vector<std::string> distinct;
    for (const char* key : {"KeyA", "Space", "ShiftLeft", "Enter", "Backspace", "Comma", "Digit1", "Tab", "Escape", "F1", "CapsLock"}) {
        const auto clip = bank->binding(Group::keyboard, key).press;
        const auto* data = bank->clip(clip);
        bool seen = false;
        for (const auto& existing : distinct) if (bank->clip(existing)->data() == data->data()) seen = true;
        if (!seen) distinct.push_back(clip);
    }
    std::uint64_t generation = 10;
    for (const auto& clip : distinct) sink.play(command(Group::keyboard, Kind::press, clip, ++generation));
    auto pooled = output.take();
    CHECK(pooled.size() == distinct.size());

    // Wheel sounds keep their onset and queue later pulses in order.
    output.finish_all();
    sink.play(command(Group::mouse, Kind::wheel, mouse_click, 100));
    auto wheel = output.take();
    CHECK(wheel.size() == 2); // 5 ms onset prefix followed by the tail
    if (wheel.size() == 2) {
        CHECK(wheel[0].frames == sample_rate / 200 && wheel[0].context != 0);
        const auto onset = wheel[0].context;
        sink.play(command(Group::mouse, Kind::wheel, mouse_click, 101));
        sink.play(command(Group::mouse, Kind::wheel, mouse_click, 102));
        CHECK(output.take().empty());
        sink.update(Group::mouse, onset, core);
        auto next = output.take();
        CHECK(next.size() == 2 && next[0].context != 0 && next[0].context != onset);
        if (next.size() == 2) {
            sink.update(Group::mouse, next[0].context, core);
            auto third = output.take();
            CHECK(third.size() == 2);
        }
    }

    // A mouse button press preempts queued wheel sounds.
    sink.play(command(Group::mouse, Kind::wheel, mouse_click, 103));
    CHECK(output.take().empty());
    sink.play(command(Group::mouse, Kind::press, mouse_click, 104));
    auto press = output.take();
    CHECK(press.size() == 1 && press[0].context == 0);

    // Stopping clears queued wheel sounds.
    sink.play(command(Group::mouse, Kind::wheel, mouse_click, 105));
    output.take();
    sink.play(command(Group::mouse, Kind::wheel, mouse_click, 106));
    sink.stop(Group::mouse);
    output.finish_all();
    sink.update(Group::mouse, 0, core);
    CHECK(output.take().empty());

    sink.shutdown();
    CHECK(output.live_voices() == 0);

    // A skin with ten distinct samples: the pool plays eight at once and drops the rest.
    namespace fs = std::filesystem;
    const auto dir = fs::current_path() / ("audio-fixture-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir / "keyboard");
    struct Cleanup { fs::path p; ~Cleanup() { std::error_code ec; fs::remove_all(p, ec); } } cleanup{dir};
    std::string keys;
    for (int i = 0; i < 10; ++i) {
        const auto name = "tone" + std::to_string(i) + ".wav";
        std::ofstream out(dir / "keyboard" / name, std::ios::binary);
        const std::uint32_t frames = 4800, data_bytes = frames * 2;
        auto u32 = [&](std::uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
        auto u16 = [&](std::uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
        out << "RIFF"; u32(36 + data_bytes); out << "WAVE" << "fmt "; u32(16); u16(1); u16(1);
        u32(48000); u32(96000); u16(2); u16(16); out << "data"; u32(data_bytes);
        for (std::uint32_t f = 0; f < frames; ++f) {
            const auto value = static_cast<std::int16_t>(3000 * std::sin(2 * 3.141592653589793 * (200 + 50 * i) * f / 48000.0));
            u16(static_cast<std::uint16_t>(value));
        }
        out.close();
        keys += std::string(i ? "," : "") + "\"Key" + static_cast<char>('A' + i) + "\": {\"press\": \"keyboard/" + name + "\"}";
    }
    {
        std::ofstream manifest(dir / "skin.json", std::ios::binary);
        manifest << "{\"schema_version\":1,\"id\":\"pool\",\"name\":\"pool\",\"keyboard\":{\"default\":{\"repeat\":true},\"keys\":{"
                 << keys << "}}}";
    }
    const auto pool_bank = std::make_shared<const SoundBank>(SoundBank::native_skin(dir / "skin.json"));
    RecordingOutput pool_output;
    XAudioSink pool_sink;
    CHECK(pool_sink.start(nullptr, pool_output));
    CHECK(pool_sink.set_bank(pool_bank));
    pool_sink.set_volume(Group::keyboard, 0.f);
    pool_output.take();
    for (int i = 0; i < 10; ++i) {
        const auto clip = pool_bank->binding(Group::keyboard, std::string("Key") + static_cast<char>('A' + i)).press;
        pool_sink.play(command(Group::keyboard, Kind::press, clip, 200 + i));
    }
    CHECK(pool_output.take().size() == 8);
    // Replacing the bank releases every voice.
    CHECK(pool_sink.set_bank(bank));
    CHECK(pool_output.live_voices() == 1); // Only the mouse group voice remains.
    pool_sink.shutdown();
    CHECK(pool_output.live_voices() == 0);

    if (failures) return 1;
    std::cout << "Audio sink tests passed\n";
    return 0;
}

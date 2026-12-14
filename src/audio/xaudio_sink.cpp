#include "audio/xaudio_sink.hpp"
#include <algorithm>
#include <utility>
#include <memory>

namespace keythock {
namespace {
constexpr auto wheel_onset_frames = sample_rate / 200; // 5 ms of source audio
constexpr std::size_t max_pending_wheel_sounds = 4;
constexpr WAVEFORMATEX pcm_format{WAVE_FORMAT_IEEE_FLOAT, 2, sample_rate,
    sample_rate * 2 * sizeof(float), 2 * sizeof(float), 32, 0};
}

namespace {
class EngineOutput final : public VoiceOutput {
public:
    explicit EngineOutput(IXAudio2* engine) : engine_(engine) {}
    HRESULT create(IXAudio2SourceVoice** voice, IXAudio2VoiceCallback* callback) override {
        return engine_->CreateSourceVoice(voice, &pcm_format, XAUDIO2_VOICE_NOPITCH, 1.0f, callback);
    }
    void destroy(IXAudio2SourceVoice* voice) override { voice->DestroyVoice(); }
    HRESULT stop(IXAudio2SourceVoice* voice) override { return voice->Stop(); }
    HRESULT flush(IXAudio2SourceVoice* voice) override { return voice->FlushSourceBuffers(); }
    HRESULT submit(IXAudio2SourceVoice* voice, const XAUDIO2_BUFFER& buffer) override { return voice->SubmitSourceBuffer(&buffer); }
    HRESULT start(IXAudio2SourceVoice* voice) override { return voice->Start(); }
    HRESULT set_volume(IXAudio2SourceVoice* voice, float volume) override { return voice->SetVolume(volume); }
    void state(IXAudio2SourceVoice* voice, XAUDIO2_VOICE_STATE& state, UINT32 flags) const override { voice->GetState(&state, flags); }
private:
    IXAudio2* engine_;
};
}

XAudioSink::XAudioSink() : bank_(std::make_shared<const SoundBank>(SoundBank::builtin())) {}
XAudioSink::~XAudioSink() { shutdown(); }
bool XAudioSink::set_bank(std::shared_ptr<const SoundBank> bank) {
    if (engine_ && !replace_group_voices()) return false;
    destroy_keyboard_voices();
    bank_ = std::move(bank);
    return true;
}
void XAudioSink::set_volume(Group g, float value) {
    auto& c = channel(g); c.volume = std::clamp(value, 0.f, 2.f);
    if (c.voice) output_->set_volume(c.voice, c.volume * c.gain * 0.5f);
    if (g == Group::keyboard) {
        for (const auto& slot : keyboard_voices_) {
            if (slot.voice) output_->set_volume(slot.voice, c.volume * slot.gain * 0.5f);
        }
    }
}
bool XAudioSink::start(HWND window, VoiceOutput& output) {
    shutdown();
    output_ = &output;
    for (auto g : {Group::keyboard, Group::mouse}) {
        auto& c = channel(g);
        c.callback.window = window;
        c.callback.group = g;
    }
    return replace_group_voices();
}
bool XAudioSink::start(HWND window) {
    shutdown();
    start_error_ = ERROR_SUCCESS;
    // Load the inbox Windows 8 component without importing XAudio2.9.
    module_ = LoadLibraryExW(L"xaudio2_8.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module_) { start_error_ = GetLastError(); return false; }
    using Create = HRESULT (WINAPI*)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
    auto create = reinterpret_cast<Create>(GetProcAddress(module_, "XAudio2Create"));
    if (!create) { start_error_ = ERROR_PROC_NOT_FOUND; shutdown(); return false; }
    // XAudio2 reports failures as HRESULTs, which it does not store in GetLastError().
    HRESULT hr = create(&engine_, 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (SUCCEEDED(hr)) hr = engine_->CreateMasteringVoice(&master_);
    if (FAILED(hr)) { start_error_ = static_cast<DWORD>(hr); shutdown(); return false; }
    for (auto g : {Group::keyboard, Group::mouse}) {
        auto& c = channel(g);
        c.callback.window = window;
        c.callback.group = g;
    }
    engine_output_ = std::make_unique<EngineOutput>(engine_);
    output_ = engine_output_.get();
    if (!replace_group_voices()) { start_error_ = static_cast<DWORD>(voice_error_); shutdown(); return false; }
    return true;
}
bool XAudioSink::replace_group_voices() {
    std::array<IXAudio2SourceVoice*,2> voices{};
    auto& mouse = channel(Group::mouse);
    auto& voice = voices[static_cast<unsigned>(Group::mouse)];
    const HRESULT created = output_->create(&voice, &mouse.callback);
    if (FAILED(created)) { voice_error_ = created; return false; }
    output_->set_volume(voice, mouse.volume * 0.5f);
    // Destroy the old voices before releasing the sound bank that owns their buffers.
    for (std::size_t i=0;i<channels_.size();++i) {
        auto& channel=channels_[i];
        if (channel.voice) output_->destroy(channel.voice);
        channel.voice=voices[i];
        channel.generation=0;
        channel.onset=0;

        channel.wheel_pending.clear();
        channel.gain=1.f;
    }
    return true;
}
void XAudioSink::shutdown() {
    stop_preview();
    destroy_keyboard_voices();
    for (auto& c : channels_) {
        if (c.voice) output_->destroy(c.voice);
        c.voice = nullptr;
        c.generation = 0;
        c.onset = 0;

        c.wheel_pending.clear();
    }
    if (master_) master_->DestroyVoice();
    master_ = nullptr;
    if (engine_) engine_->Release();
    engine_ = nullptr;
    if (module_) FreeLibrary(module_);
    module_ = nullptr;
    output_ = nullptr;
    engine_output_.reset();
}
void XAudioSink::set_preview_volume(float value) {
    preview_volume_ = std::clamp(value, 0.f, 1.f);
    if (preview_voice_) output_->set_volume(preview_voice_, preview_volume_ * 0.5f);
}
void XAudioSink::stop_preview() {
    if (preview_voice_) output_->destroy(preview_voice_);
    preview_voice_ = nullptr;
    preview_pcm_.reset();
}
bool XAudioSink::preview(PCM pcm) {
    stop_preview();
    if (!pcm || pcm->empty() || preview_volume_ == 0.f) return true;
    if (!output_ || FAILED(output_->create(&preview_voice_, nullptr)))
        return false;
    preview_pcm_ = std::move(pcm);
    XAUDIO2_BUFFER buffer{}; buffer.Flags=XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes=static_cast<UINT32>(preview_pcm_->size()*sizeof(float));
    buffer.pAudioData=reinterpret_cast<const BYTE*>(preview_pcm_->data());
    if (SUCCEEDED(output_->set_volume(preview_voice_, preview_volume_ * 0.5f)) &&
        SUCCEEDED(output_->submit(preview_voice_, buffer)) && SUCCEEDED(output_->start(preview_voice_)))
        return true;
    stop_preview();
    return false;
}
void XAudioSink::stop(Group g) {
    if (g == Group::keyboard) {
        for (auto& slot : keyboard_voices_) {
            if (!slot.clip) continue;
            output_->stop(slot.voice);
            output_->flush(slot.voice);
            slot.clip = nullptr;
        }
    }
    auto& c = channel(g);
    if (c.voice) { output_->stop(c.voice); output_->flush(c.voice); }
    c.generation = 0;
    c.onset = 0;

    c.wheel_pending.clear();
    c.gain = 1.f;
}
void XAudioSink::play(const Command& command) {
    auto& c = channel(command.group);
    if (command.group == Group::keyboard) {
        play_keyboard(c, command);
        return;
    }
    const auto* clip = bank_->clip(command.clip);
    if (c.onset && command.kind == Kind::wheel) {
        if (clip) {
            // Keep a short burst in order without building a long playback backlog.
            if (c.wheel_pending.size() == max_pending_wheel_sounds) c.wheel_pending.pop_front();
            c.wheel_pending.push_back(command);
        }
        c.generation = command.generation;
        return;
    }
    if (command.group == Group::mouse) {
        c.onset = 0;
        c.wheel_pending.clear();
    }
    c.generation = command.generation;
    if (c.voice && clip) start_clip(c, command, *clip);
    else c.callback.notify();
}
void XAudioSink::start_clip(Channel& c, const Command& command, const Clip& clip) {
    output_->stop(c.voice);
    output_->flush(c.voice);
    c.gain = command.gain;
    const auto* pcm = reinterpret_cast<const BYTE*>(clip.data());
    constexpr auto frame_bytes = 2 * sizeof(float);
    const auto prefix = command.kind == Kind::wheel
        ? std::min<std::size_t>(clip.frames, wheel_onset_frames) : 0;
    if (prefix) {
        if (++c.next_onset == 0) ++c.next_onset;
        c.onset = static_cast<LPARAM>(c.next_onset);
    }
    XAUDIO2_BUFFER first{};
    first.Flags = prefix && prefix < clip.frames ? 0 : XAUDIO2_END_OF_STREAM;
    first.AudioBytes = static_cast<UINT32>((prefix ? prefix : clip.frames) * frame_bytes);
    first.pAudioData = pcm;
    first.pContext = reinterpret_cast<void*>(c.onset);
    XAUDIO2_BUFFER tail{};
    tail.Flags = XAUDIO2_END_OF_STREAM;
    tail.AudioBytes = static_cast<UINT32>((clip.frames - prefix) * frame_bytes);
    tail.pAudioData = pcm + prefix * frame_bytes;
    if (SUCCEEDED(output_->set_volume(c.voice, c.volume * c.gain * 0.5f)) &&
        SUCCEEDED(output_->submit(c.voice, first)) &&
        (first.Flags || SUCCEEDED(output_->submit(c.voice, tail))) &&
        SUCCEEDED(output_->start(c.voice))) return;

    c.onset = 0;
    c.wheel_pending.clear();
    output_->stop(c.voice);
    output_->flush(c.voice);
    c.callback.notify();
}
void XAudioSink::destroy_keyboard_voices() {
    for (auto& slot : keyboard_voices_) {
        if (slot.voice) output_->destroy(slot.voice);
        slot = {};
    }
}
bool XAudioSink::keyboard_busy() const {
    return std::any_of(keyboard_voices_.begin(), keyboard_voices_.end(), [this](const KeyboardVoice& slot) {
        if (!slot.clip) return false;
        XAUDIO2_VOICE_STATE state{};
        output_->state(slot.voice, state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        return state.BuffersQueued != 0;
    });
}
void XAudioSink::play_keyboard(Channel& channel, const Command& command) {
    channel.generation = command.generation;
    const auto* clip = bank_ ? bank_->clip(command.clip) : nullptr;
    if (!output_ || !clip) {
        channel.callback.notify();
        return;
    }
    KeyboardVoice* idle = nullptr;
    KeyboardVoice* matching = nullptr;
    for (auto& slot : keyboard_voices_) {
        if (!slot.clip) {
            if (!idle) idle = &slot;
            continue;
        }
        const bool same = slot.clip->data() == clip->data() && slot.clip->frames == clip->frames;
        XAUDIO2_VOICE_STATE state{};
        output_->state(slot.voice, state, same ? 0 : XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (!state.BuffersQueued) {
            slot.clip = nullptr;
            if (!idle) idle = &slot;
        } else if (same) {
            // Let the original onset finish when the same sample is triggered together.
            if (state.SamplesPlayed < sample_rate / 200) return;
            matching = &slot;
        } else if (command.kind == Kind::repeat) {
            // Repeats wait for foreground key sounds to finish.
            return;
        } else if (slot.kind == Kind::repeat && command.kind == Kind::press) {
            output_->stop(slot.voice);
            output_->flush(slot.voice);
            slot.clip = nullptr;
            if (!idle) idle = &slot;
        }
    }
    auto* slot = matching ? matching : idle;
    if (!slot) return; // A full pool preserves the already-started sounds.
    if (!slot->voice && FAILED(output_->create(&slot->voice, &channel.callback))) {
        channel.callback.notify();
        return;
    }
    output_->stop(slot->voice);
    output_->flush(slot->voice);
    slot->clip = nullptr;
    XAUDIO2_BUFFER buffer{};
    buffer.Flags = XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes = static_cast<UINT32>(clip->frames * 2 * sizeof(float));
    buffer.pAudioData = reinterpret_cast<const BYTE*>(clip->data());
    if (SUCCEEDED(output_->set_volume(slot->voice, channel.volume * command.gain * 0.5f)) &&
        SUCCEEDED(output_->submit(slot->voice, buffer)) && SUCCEEDED(output_->start(slot->voice))) {
        slot->clip = clip;
        slot->kind = command.kind;
        slot->gain = command.gain;
        return;
    }
    output_->stop(slot->voice);
    output_->flush(slot->voice);
    channel.callback.notify();
}
void XAudioSink::update(Group g, LPARAM buffer_context, Arbiter& core) {
    auto& c = channel(g);
    if (!c.generation) return;
    if (g == Group::keyboard) {
        if (!keyboard_busy()) {
            core.completed(g, c.generation);
            c.generation = 0;
        }
        return;
    }
    XAUDIO2_VOICE_STATE state{};
    if (c.voice) output_->state(c.voice, state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if (c.onset && (c.onset == buffer_context || !state.BuffersQueued)) {
        c.onset = 0;
        if (!c.wheel_pending.empty()) {
            auto pending = std::move(c.wheel_pending.front());
            c.wheel_pending.pop_front();
            if (const auto* clip = bank_->clip(pending.clip)) {
                start_clip(c, pending, *clip);
                return;
            }
        }
    }
    if (!state.BuffersQueued) {
        core.completed(g, c.generation);
        c.generation = 0;
    }
}
}

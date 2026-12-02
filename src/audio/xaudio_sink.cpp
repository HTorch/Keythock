#include "audio/xaudio_sink.hpp"
#include <algorithm>

namespace keythock {
namespace {
constexpr WAVEFORMATEX pcm_format{WAVE_FORMAT_IEEE_FLOAT, 2, sample_rate,
    sample_rate * 2 * sizeof(float), 2 * sizeof(float), 32, 0};
}
XAudioSink::XAudioSink() : bank_(std::make_shared<const SoundBank>(SoundBank::builtin())) {}
XAudioSink::~XAudioSink() { shutdown(); }
bool XAudioSink::set_bank(std::shared_ptr<const SoundBank> bank) {
    if (engine_ && !replace_group_voices()) return false;
    bank_ = std::move(bank);
    return true;
}
void XAudioSink::set_volume(Group g, float value) {
    auto& c = channel(g); c.volume = std::clamp(value, 0.f, 2.f);
    if (c.voice) c.voice->SetVolume(c.volume * c.gain * 0.5f);
}
bool XAudioSink::start(HWND window) {
    shutdown();
    // Load the inbox Windows 8 component without importing XAudio2.9.
    module_ = LoadLibraryExW(L"xaudio2_8.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module_) return false;
    using Create = HRESULT (WINAPI*)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
    auto create = reinterpret_cast<Create>(GetProcAddress(module_, "XAudio2Create"));
    if (!create || FAILED(create(&engine_, 0, XAUDIO2_DEFAULT_PROCESSOR)) ||
        FAILED(engine_->CreateMasteringVoice(&master_))) { shutdown(); return false; }
    for (auto g : {Group::keyboard, Group::mouse}) {
        auto& c = channel(g);
        c.callback.window = window;
        c.callback.group = g;
    }
    if (!replace_group_voices()) { shutdown(); return false; }
    return true;
}
bool XAudioSink::replace_group_voices() {
    decltype(channels_)::size_type created=0;
    std::array<IXAudio2SourceVoice*,2> voices{};
    for (auto& channel : channels_) {
        if (FAILED(engine_->CreateSourceVoice(&voices[created], &pcm_format, XAUDIO2_VOICE_NOPITCH,
            1.0f, &channel.callback))) {
            for (auto* voice : voices) if (voice) voice->DestroyVoice();
            return false;
        }
        voices[created++]->SetVolume(channel.volume * 0.5f);
    }
    // Destroy the old voices before releasing the sound bank that owns their buffers.
    for (std::size_t i=0;i<channels_.size();++i) {
        auto& channel=channels_[i];
        if (channel.voice) channel.voice->DestroyVoice();
        channel.voice=voices[i];
        channel.generation=0;
        channel.gain=1.f;
    }
    return true;
}
void XAudioSink::shutdown() {
    stop_preview();
    for (auto& c : channels_) {
        if (c.voice) c.voice->DestroyVoice();
        c.voice = nullptr;
        c.generation = 0;
    }
    if (master_) master_->DestroyVoice();
    master_ = nullptr;
    if (engine_) engine_->Release();
    engine_ = nullptr;
    if (module_) FreeLibrary(module_);
    module_ = nullptr;
}
void XAudioSink::set_preview_volume(float value) {
    preview_volume_ = std::clamp(value, 0.f, 1.f);
    if (preview_voice_) preview_voice_->SetVolume(preview_volume_ * 0.5f);
}
void XAudioSink::stop_preview() {
    if (preview_voice_) preview_voice_->DestroyVoice();
    preview_voice_ = nullptr;
    preview_pcm_.reset();
}
bool XAudioSink::preview(PCM pcm) {
    stop_preview();
    if (!pcm || pcm->empty() || preview_volume_ == 0.f) return true;
    if (!engine_ || FAILED(engine_->CreateSourceVoice(&preview_voice_, &pcm_format, XAUDIO2_VOICE_NOPITCH, 1.0f)))
        return false;
    preview_pcm_ = std::move(pcm);
    XAUDIO2_BUFFER buffer{}; buffer.Flags=XAUDIO2_END_OF_STREAM;
    buffer.AudioBytes=static_cast<UINT32>(preview_pcm_->size()*sizeof(float));
    buffer.pAudioData=reinterpret_cast<const BYTE*>(preview_pcm_->data());
    if (SUCCEEDED(preview_voice_->SetVolume(preview_volume_ * 0.5f)) &&
        SUCCEEDED(preview_voice_->SubmitSourceBuffer(&buffer)) && SUCCEEDED(preview_voice_->Start()))
        return true;
    stop_preview();
    return false;
}
void XAudioSink::stop(Group g) {
    auto& c = channel(g);
    if (c.voice) { c.voice->Stop(); c.voice->FlushSourceBuffers(); }
    c.generation = 0;
    c.gain = 1.f;
}
void XAudioSink::play(const Command& command) {
    auto& c = channel(command.group);
    stop(command.group);
    c.generation = command.generation;
    c.gain = command.gain;
    const auto* clip = bank_ ? bank_->clip(command.clip) : nullptr;
    if (c.voice && clip) {
        XAUDIO2_BUFFER buffer{};
        buffer.Flags = XAUDIO2_END_OF_STREAM;
        buffer.AudioBytes = static_cast<UINT32>(clip->frames * 2 * sizeof(float));
        buffer.pAudioData = reinterpret_cast<const BYTE*>(clip->data());
        if (SUCCEEDED(c.voice->SetVolume(c.volume * c.gain * 0.5f)) &&
            SUCCEEDED(c.voice->SubmitSourceBuffer(&buffer)) && SUCCEEDED(c.voice->Start())) return;
        c.voice->Stop(); c.voice->FlushSourceBuffers();
    }
    c.callback.notify();
}
void XAudioSink::update(Group g, Arbiter& core) {
    auto& c = channel(g);
    if (!c.generation) return;
    XAUDIO2_VOICE_STATE state{};
    if (c.voice) c.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if (!state.BuffersQueued) {
        core.completed(g, c.generation);
        c.generation = 0;
    }
}
}

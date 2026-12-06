#pragma once
#include <windows.h>
#include <xaudio2.h>
#include <array>
#include "core/arbiter.hpp"
#include "assets/sound_bank.hpp"

namespace keythock {
constexpr UINT audio_changed = WM_APP + 1;
class XAudioSink final : public AudioSink {
public:
    XAudioSink();
    ~XAudioSink() override;
    bool start(HWND);
    void shutdown();
    void play(const Command&) override;
    void stop(Group) override;
    void update(Group, Arbiter&);
    bool set_bank(std::shared_ptr<const SoundBank> bank);
    void set_volume(Group, float);
    bool preview(PCM);
    void stop_preview();
    void set_preview_volume(float);
private:
    class Callback final : public IXAudio2VoiceCallback {
    public:
        HWND window = nullptr;
        Group group = Group::keyboard;
        void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
        void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
        void STDMETHODCALLTYPE OnStreamEnd() override {}
        void STDMETHODCALLTYPE OnBufferStart(void*) override {}
        void STDMETHODCALLTYPE OnBufferEnd(void*) override { notify(); }
        void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
        void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override { notify(); }
        void notify() const { PostMessageW(window, audio_changed, static_cast<WPARAM>(group), 0); }
    };
    struct Channel {
        Callback callback;
        IXAudio2SourceVoice* voice = nullptr;
        std::uint64_t generation = 0;
        float volume = 1.f;
        float gain = 1.f;
    };
    struct KeyboardVoice {
        IXAudio2SourceVoice* voice = nullptr;
        const Clip* clip = nullptr;
        Kind kind = Kind::press;
        float gain = 1.f;
    };
    std::array<KeyboardVoice,8> keyboard_voices_;
    std::array<Channel,2> channels_;
    HMODULE module_ = nullptr;
    IXAudio2* engine_ = nullptr;
    IXAudio2MasteringVoice* master_ = nullptr;
    IXAudio2SourceVoice* preview_voice_ = nullptr;
    PCM preview_pcm_;
    float preview_volume_ = 0.65f;
    std::shared_ptr<const SoundBank> bank_;
    bool replace_group_voices();
    void play_keyboard(Channel&, const Command&);
    void destroy_keyboard_voices();
    bool keyboard_busy() const;
    Channel& channel(Group g) { return channels_[static_cast<unsigned>(g)]; }
};
}

#pragma once
#include <windows.h>
#include <xaudio2.h>
#include <array>
#include <deque>
#include <memory>
#include "core/arbiter.hpp"
#include "assets/sound_bank.hpp"

namespace keythock {
constexpr UINT audio_changed = WM_APP + 1;

// The source-voice operations XAudioSink relies on. Tests substitute a recorder so the
// voice pool and wheel queue can be checked without an audio device.
class VoiceOutput {
public:
    virtual ~VoiceOutput() = default;
    virtual HRESULT create(IXAudio2SourceVoice** voice, IXAudio2VoiceCallback* callback) = 0;
    virtual void destroy(IXAudio2SourceVoice* voice) = 0;
    virtual HRESULT stop(IXAudio2SourceVoice* voice) = 0;
    virtual HRESULT flush(IXAudio2SourceVoice* voice) = 0;
    virtual HRESULT submit(IXAudio2SourceVoice* voice, const XAUDIO2_BUFFER& buffer) = 0;
    virtual HRESULT start(IXAudio2SourceVoice* voice) = 0;
    virtual HRESULT set_volume(IXAudio2SourceVoice* voice, float volume) = 0;
    virtual void state(IXAudio2SourceVoice* voice, XAUDIO2_VOICE_STATE& state, UINT32 flags) const = 0;
};

class XAudioSink final : public AudioSink {
public:
    XAudioSink();
    ~XAudioSink() override;
    bool start(HWND);
    // Win32 error or HRESULT recorded when start() failed.
    DWORD start_error() const { return start_error_; }
    // Uses the supplied output instead of XAudio2. The output must outlive the sink.
    bool start(HWND, VoiceOutput&);
    void shutdown();
    void play(const Command&) override;
    void stop(Group) override;
    void update(Group, LPARAM buffer_context, Arbiter&);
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
        void STDMETHODCALLTYPE OnBufferEnd(void* context) override { notify(context); }
        void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
        void STDMETHODCALLTYPE OnVoiceError(void* context, HRESULT) override { notify(context); }
        void notify(void* context = nullptr) const {
            PostMessageW(window, audio_changed, static_cast<WPARAM>(group), reinterpret_cast<LPARAM>(context));
        }
    };
    struct Channel {
        Callback callback;
        IXAudio2SourceVoice* voice = nullptr;
        std::uint64_t generation = 0;
        UINT_PTR next_onset = 0;
        LPARAM onset = 0;
        std::deque<Command> wheel_pending;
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
    DWORD start_error_ = ERROR_SUCCESS;
    IXAudio2* engine_ = nullptr;
    IXAudio2MasteringVoice* master_ = nullptr;
    IXAudio2SourceVoice* preview_voice_ = nullptr;
    PCM preview_pcm_;
    float preview_volume_ = 0.65f;
    std::shared_ptr<const SoundBank> bank_;
    VoiceOutput* output_ = nullptr;
    std::unique_ptr<VoiceOutput> engine_output_;
    bool replace_group_voices();
    HRESULT voice_error_ = S_OK;
    void play_keyboard(Channel&, const Command&);
    void destroy_keyboard_voices();
    bool keyboard_busy() const;
    void start_clip(Channel&, const Command&, const Clip&);
    Channel& channel(Group g) { return channels_[static_cast<unsigned>(g)]; }
};
}

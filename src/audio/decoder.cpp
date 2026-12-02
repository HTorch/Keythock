#include "audio/decoder.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string_view>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif
#define DR_WAV_IMPLEMENTATION
#define DR_WAV_NO_STDIO
#include "dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_STDIO
#include "dr_flac.h"
#define STB_VORBIS_NO_STDIO
#include "stb_vorbis.c"

namespace keythock {
namespace {
struct Raw { unsigned rate = 0, channels = 0; std::vector<float> data; };
std::vector<unsigned char> read_file(const std::filesystem::path& p, std::uintmax_t n) {
    std::vector<unsigned char> bytes(static_cast<std::size_t>(n));
    std::ifstream in(p, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) throw std::runtime_error("Cannot read audio file");
    return bytes;
}
template<class Decode>
Raw read_frames(unsigned rate, unsigned channels, std::uint64_t frames, Decode decode) {
    if (!rate || !channels || channels > 8 || rate > 384000 || !frames || frames > pcm_budget / sizeof(float) / channels)
        throw std::runtime_error("Unsupported or oversized decoded audio");
    Raw raw{rate, channels, std::vector<float>(static_cast<std::size_t>(frames) * channels)};
    auto got = decode(raw.data.data(), frames);
    if (!got || got > frames) throw std::runtime_error("Invalid decoded audio");
    raw.data.resize(static_cast<std::size_t>(got) * channels);
    return raw;
}
constexpr std::string_view bundled_formats[]{".wav",".wave",".ogg",".oga",".mp3",".flac"};
#ifdef _WIN32
constexpr std::string_view system_formats[]{".aac",".adts",".m4a",".mp4",".wma",".opus",".webm"};
#endif

std::string extension(const std::filesystem::path& p) {
    auto ext=p.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    return ext;
}

Raw decode(const std::vector<unsigned char>& bytes, const std::string& ext) {
    if (ext == ".wav" || ext == ".wave") {
        drwav wav{};
        if (!drwav_init_memory(&wav, bytes.data(), bytes.size(), nullptr)) throw std::runtime_error("Invalid WAV");
        struct Guard { drwav& w; ~Guard() { drwav_uninit(&w); } } guard{wav};
        return read_frames(wav.sampleRate, wav.channels, wav.totalPCMFrameCount, [&](float* dst, std::uint64_t n){ return drwav_read_pcm_frames_f32(&wav, n, dst); });
    }
    if (ext == ".mp3") {
        drmp3 mp3{};
        if (!drmp3_init_memory(&mp3, bytes.data(), bytes.size(), nullptr)) throw std::runtime_error("Invalid MP3");
        struct Guard { drmp3& m; ~Guard() { drmp3_uninit(&m); } } guard{mp3};
        return read_frames(mp3.sampleRate, mp3.channels, drmp3_get_pcm_frame_count(&mp3), [&](float* dst, std::uint64_t n){ return drmp3_read_pcm_frames_f32(&mp3, n, dst); });
    }
    if (ext == ".flac") {
        std::unique_ptr<drflac, decltype(&drflac_close)> flac(drflac_open_memory(bytes.data(), bytes.size(), nullptr), drflac_close);
        if (!flac) throw std::runtime_error("Invalid FLAC");
        return read_frames(flac->sampleRate, flac->channels, flac->totalPCMFrameCount, [&](float* dst, std::uint64_t n){ return drflac_read_pcm_frames_f32(flac.get(), n, dst); });
    }
    if (ext == ".ogg" || ext == ".oga") {
        int error = 0;
        std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> ogg(stb_vorbis_open_memory(bytes.data(), static_cast<int>(bytes.size()), &error, nullptr), stb_vorbis_close);
        if (!ogg) throw std::runtime_error("Invalid Ogg Vorbis");
        const auto info = stb_vorbis_get_info(ogg.get());
        return read_frames(info.sample_rate, static_cast<unsigned>(info.channels), stb_vorbis_stream_length_in_samples(ogg.get()), [&](float* dst, std::uint64_t n){
            return static_cast<std::uint64_t>(stb_vorbis_get_samples_float_interleaved(ogg.get(), info.channels, dst, static_cast<int>(n * info.channels)));
        });
    }
    throw std::runtime_error("Unsupported audio format");
}
#ifdef _WIN32
void require_media(HRESULT result) {
    if (FAILED(result)) throw std::runtime_error("Windows could not decode this audio file");
}

struct SystemLibrary {
    HMODULE handle;
    explicit SystemLibrary(const wchar_t* name) : handle(LoadLibraryExW(name,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        if (!handle) throw std::runtime_error("Windows Media Foundation is unavailable");
    }
    ~SystemLibrary(){ FreeLibrary(handle); }

    template<class Function>
    Function load(const char* name) const {
        const auto symbol=GetProcAddress(handle,name);
        if (!symbol) throw std::runtime_error("Windows Media Foundation is unavailable");
        static_assert(sizeof(Function)==sizeof(symbol));
        Function function;
        std::memcpy(&function,&symbol,sizeof(function));
        return function;
    }
};

Raw decode_system(const std::filesystem::path& path, std::size_t budget) {
    using Microsoft::WRL::ComPtr;
    const SystemLibrary platform(L"mfplat.dll"), reader_library(L"mfreadwrite.dll");
    const auto initialize=platform.load<decltype(&MFStartup)>("MFStartup");
    const auto shutdown=platform.load<decltype(&MFShutdown)>("MFShutdown");
    const auto create_type=platform.load<decltype(&MFCreateMediaType)>("MFCreateMediaType");
    const auto create_reader=reader_library.load<decltype(&MFCreateSourceReaderFromURL)>("MFCreateSourceReaderFromURL");
    const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if (com!=RPC_E_CHANGED_MODE) require_media(com);
    struct ComScope { bool active; ~ComScope(){if(active) CoUninitialize();} } com_scope{SUCCEEDED(com)};
    require_media(initialize(MF_VERSION,MFSTARTUP_NOSOCKET));
    struct MediaScope { decltype(&MFShutdown) shutdown; ~MediaScope(){shutdown();} } media{shutdown};

    ComPtr<IMFSourceReader> reader;
    require_media(create_reader(std::filesystem::absolute(path).c_str(),nullptr,&reader));
    constexpr DWORD stream=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    require_media(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE));
    require_media(reader->SetStreamSelection(stream,TRUE));

    ComPtr<IMFMediaType> output;
    require_media(create_type(&output));
    require_media(output->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));
    require_media(output->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM));
    require_media(reader->SetCurrentMediaType(stream,nullptr,output.Get()));
    require_media(reader->GetCurrentMediaType(stream,&output));

    UINT32 rate=0,channels=0,bits=0;
    require_media(output->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate));
    require_media(output->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels));
    require_media(output->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits));
    if (!rate || rate>384000 || !channels || channels>8 || (bits!=8 && bits!=16 && bits!=24 && bits!=32))
        throw std::runtime_error("Unsupported Windows PCM format");

    Raw raw{rate,channels,{}};
    const auto output_frames=budget/(2*sizeof(float));
    const auto max_input_frames=(std::min<std::uint64_t>)(pcm_budget/(sizeof(float)*channels),
        static_cast<std::uint64_t>(output_frames)*rate/sample_rate);
    const auto sample_bytes=bits/8;
    const auto frame_bytes=sample_bytes*channels;
    for (;;) {
        DWORD flags=0;
        ComPtr<IMFSample> sample;
        require_media(reader->ReadSample(stream,0,nullptr,&flags,nullptr,&sample));
        if (flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))
            throw std::runtime_error("Windows audio stream changed format during decoding");
        if (sample) {
            ComPtr<IMFMediaBuffer> buffer;
            require_media(sample->ConvertToContiguousBuffer(&buffer));
            BYTE* data=nullptr;
            DWORD size=0;
            require_media(buffer->Lock(&data,nullptr,&size));
            struct BufferScope { IMFMediaBuffer* buffer; ~BufferScope(){buffer->Unlock();} } lock{buffer.Get()};
            if (size%frame_bytes || size/frame_bytes>max_input_frames-raw.data.size()/channels)
                throw std::runtime_error("Unsupported or oversized decoded audio");
            for (DWORD offset=0;offset<size;offset+=sample_bytes) {
                const auto bytes=data+offset;
                if (bits==8) {
                    raw.data.push_back((static_cast<int>(bytes[0])-128)/128.f);
                    continue;
                }
                std::int64_t value=0;
                for (UINT32 byte=0;byte<sample_bytes;++byte) value|=static_cast<std::int64_t>(bytes[byte])<<(byte*8);
                const auto sign=std::int64_t{1}<<(bits-1);
                if (value>=sign) value-=sign*2;
                raw.data.push_back(static_cast<float>(value)/static_cast<float>(sign));
            }
        }
        if (flags&MF_SOURCE_READERF_ENDOFSTREAM) break;
    }
    if (raw.data.empty()) throw std::runtime_error("No audio was found in the file");
    return raw;
}
#endif
float clean(float sample) { return std::isfinite(sample) ? std::clamp(sample, -1.f, 1.f) : 0.f; }
}
bool is_audio_file(const std::filesystem::path& path) {
    const auto ext=extension(path);
    for (const auto format:bundled_formats) if (ext==format) return true;
#ifdef _WIN32
    for (const auto format:system_formats) if (ext==format) return true;
#endif
    return false;
}

void write_wav(const std::filesystem::path& path, const float* samples, std::size_t frames) {
    const drwav_data_format format{drwav_container_riff, DR_WAVE_FORMAT_IEEE_FLOAT, 2, sample_rate, 32};
    void* data = nullptr;
    std::size_t size = 0;
    drwav wav{};
    if (!drwav_init_memory_write(&wav, &data, &size, &format, nullptr)) throw std::runtime_error("Cannot create WAV");
    const auto written = drwav_write_pcm_frames(&wav, frames, samples);
    const auto result = drwav_uninit(&wav);
    const auto release = [](void* bytes) { drwav_free(bytes, nullptr); };
    const std::unique_ptr<void, decltype(release)> buffer(data, release);
    if (result != DRWAV_SUCCESS || written != frames) throw std::runtime_error("Cannot encode WAV");
    std::ofstream out(path, std::ios::binary);
    out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    out.close();
    if (!out) throw std::runtime_error("Cannot write WAV");
}

std::wstring audio_file_patterns() {
    std::wstring patterns;
    const auto append=[&](const auto& formats) {
        for(const auto format:formats){
            if(!patterns.empty()) patterns+=L';';
            patterns+=L'*';
            patterns.append(format.begin(),format.end());
        }
    };
    append(bundled_formats);
#ifdef _WIN32
    append(system_formats);
#endif
    return patterns;
}

PCM decode_audio(const std::filesystem::path& p, std::size_t budget) {
    const auto n=std::filesystem::file_size(p);
    if (!n || n > 64u * 1024u * 1024u) throw std::runtime_error("Audio file size exceeds limit");
    const auto ext=extension(p);
    Raw raw;
#ifdef _WIN32
    const auto system_format=std::find(std::begin(system_formats),std::end(system_formats),ext)!=std::end(system_formats);
    if (system_format) raw=decode_system(p,budget);
    else {
        try { raw=decode(read_file(p,n),ext); }
        catch (const std::runtime_error&) {
            if(ext!=".wav" && ext!=".wave" && ext!=".ogg" && ext!=".oga") throw;
            raw=decode_system(p,budget);
        }
    }
#else
    raw=decode(read_file(p,n),ext);
#endif
    const auto old_frames = raw.data.size() / raw.channels;
    const auto frames = (static_cast<std::uint64_t>(old_frames) * sample_rate + raw.rate - 1) / raw.rate;
    if (!frames || frames > budget / (2 * sizeof(float))) throw std::runtime_error("Decoded PCM budget exceeded");
    auto out = std::make_shared<std::vector<float>>(static_cast<std::size_t>(frames) * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        const double pos = static_cast<double>(i) * raw.rate / sample_rate;
        auto a = std::min(static_cast<std::size_t>(pos), old_frames - 1), b = std::min(a + 1, old_frames - 1);
        auto t = static_cast<float>(pos - a);
        for (unsigned c = 0; c < 2; ++c) {
            const auto ch = raw.channels == 1 ? 0u : c;
            (*out)[2*i+c] = clean(clean(raw.data[a*raw.channels+ch]) * (1-t) + clean(raw.data[b*raw.channels+ch]) * t);
        }
    }
    return out;
}
}

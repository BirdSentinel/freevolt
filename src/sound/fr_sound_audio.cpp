#include "sound/fr_sound_market1.h"
#include "sound/fr_sound_ship1.h"
#include "sound/fr_sound_wild_west1.h"
#include "sound/fr_sound_muse1.h"
#include "sound/fr_sound_garden1.h"
#include "sound/fr_sound_toylite.h"
#include "sound/fr_sound_nhood1.h"
#include "system/fr_system_asset_scope.h"
#include "sound/fr_sound_audio.h"
#include <windows.h>
#include <mmsystem.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <fstream>
#include <filesystem>
#include <cctype>
#include <array>
#include <map>
#include <string>
#include <stdexcept>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "sound/fr_sound_common.h"
#define STB_VORBIS_NO_PUSHDATA_API
#include "../../third_party/stb/stb_vorbis.c"
namespace {
struct Clip {
    std::vector<short> pcm;
    unsigned rate = 0, channels = 0;
};
// Keep long Ogg music compressed on disk. The mixer needs only a sliding
// window plus the neighbouring samples used by its cubic resampler.
struct VorbisMusic {
    // Optional compressed audio pages extracted from a multiplexed Ogg file.
    // Must outlive the decoder, which reads directly from this storage.
    std::vector<unsigned char> compressed;
    std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> decoder;
    Clip window;
    double position = 1;
    explicit VorbisMusic(stb_vorbis* stream, std::vector<unsigned char> bytes = {})
        : compressed(std::move(bytes)), decoder(stream, stb_vorbis_close) {
        const auto info = stb_vorbis_get_info(stream);
        if (info.channels < 1 || info.channels > 2 || !info.sample_rate)
            throw std::runtime_error("Unsupported Ogg music channels/rate");
        window.channels = info.channels;
        window.rate = info.sample_rate;
        window.pcm.resize(8192 * window.channels);
        fill(window.pcm.data() + window.channels, 8191);
        std::copy_n(window.pcm.data() + window.channels, window.channels, window.pcm.data());
    }
    void fill(short* dest, int frames) {
        bool restarted = false;
        while (frames) {
            const int n = stb_vorbis_get_samples_short_interleaved(decoder.get(), window.channels, dest,
                                                                   frames * window.channels);
            if (n) {
                dest += n * window.channels;
                frames -= n;
                restarted = false;
                continue;
            }
            if (stb_vorbis_get_error(decoder.get()) != VORBIS__no_error || restarted ||
                !stb_vorbis_seek_start(decoder.get()))
                throw std::runtime_error("Cannot read/loop Ogg music stream");
            restarted = true;
        }
    }
    void prepare() {
        if (position < 4096)
            return;
        const size_t consumed = size_t(position) - 1, remaining = 8192 - consumed;
        memmove(window.pcm.data(), window.pcm.data() + consumed * window.channels,
                remaining * window.channels * sizeof(short));
        fill(window.pcm.data() + remaining * window.channels, int(consumed));
        position -= consumed;
    }
};
std::vector<unsigned char> vorbisPages(const char* path) {
    std::ifstream file(path, std::ios::binary);
    std::vector<unsigned char> audio;
    unsigned serial = 0;
    bool selected = false, first = true;
    while (file) {
        unsigned char header[27];
        file.read(reinterpret_cast<char*>(header), sizeof(header));
        if (file.gcount() == 0)
            break;
        if (first && (file.gcount() < 4 || memcmp(header, "OggS", 4)))
            return {};
        first = false;
        if (file.gcount() != sizeof(header) || memcmp(header, "OggS", 4) || header[4] != 0)
            throw std::runtime_error("Invalid multiplexed Ogg page header");
        std::vector<unsigned char> page(header, header + 27);
        const size_t segments = header[26];
        page.resize(27 + segments);
        file.read(reinterpret_cast<char*>(page.data() + 27), segments);
        if (!file)
            throw std::runtime_error("Truncated Ogg segment table");
        size_t payload = 0;
        for (size_t i = 27; i < page.size(); ++i)
            payload += page[i];
        const size_t offset = page.size();
        page.resize(offset + payload);
        file.read(reinterpret_cast<char*>(page.data() + offset), payload);
        if (!file)
            throw std::runtime_error("Truncated Ogg page payload");
        unsigned pageSerial;
        memcpy(&pageSerial, header + 14, 4);
        if (!selected && (header[5] & 2) && payload >= 7 && page[offset] == 1 &&
            !memcmp(page.data() + offset + 1, "vorbis", 6)) {
            serial = pageSerial;
            selected = true;
        }
        if (selected && pageSerial == serial) {
            if (audio.size() + page.size() > 64 * 1024 * 1024)
                throw std::runtime_error("Multiplexed Ogg audio exceeds compressed buffer limit");
            // Keep complete pages: lacing, sequence numbers and CRC stay intact.
            audio.insert(audio.end(), page.begin(), page.end());
            if (header[5] & 4)
                break;
        }
    }
    return audio;
}
std::unique_ptr<VorbisMusic> openVorbisMusic(const char* path) {
    int error = 0;
    if (auto* decoder = stb_vorbis_open_filename(path, &error, nullptr))
        return std::make_unique<VorbisMusic>(decoder);
    auto audio = vorbisPages(path);
    if (audio.empty())
        return {};
    auto* decoder = stb_vorbis_open_memory(audio.data(), int(audio.size()), &error, nullptr);
    if (!decoder)
        throw std::runtime_error("Cannot decode multiplexed Ogg Vorbis audio (code " + std::to_string(error) +
                                 ")");
    return std::make_unique<VorbisMusic>(decoder, std::move(audio));
}
Clip mediaMusic(const char* path) {
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    struct Scope {
        HRESULT com;
        bool media = false;
        ~Scope() {
            if (media)
                MFShutdown();
            if (SUCCEEDED(com))
                CoUninitialize();
        }
    } scope{com};
    auto check = [](HRESULT hr) {
        if (FAILED(hr))
            throw std::runtime_error("Cannot decode custom music (Media Foundation)");
    };
    check(MFStartup(MF_VERSION, MFSTARTUP_LITE));
    scope.media = true;
    using Microsoft::WRL::ComPtr;
    ComPtr<IMFSourceReader> reader;
    ComPtr<IMFMediaType> format, actual;
    wchar_t wide[MAX_PATH]{};
    MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH);
    check(MFCreateSourceReaderFromURL(wide, nullptr, &reader));
    check(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE));
    check(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE));
    check(MFCreateMediaType(&format));
    check(format->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio));
    check(format->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM));
    check(format->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16));
    check(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, format.Get()));
    check(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, &actual));
    Clip clip;
    check(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &clip.rate));
    check(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &clip.channels));
    if (clip.channels < 1 || clip.channels > 2 || !clip.rate)
        throw std::runtime_error("Unsupported custom music channels/rate");
    for (;;) {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        check(reader->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &sample));
        if (sample) {
            ComPtr<IMFMediaBuffer> buffer;
            check(sample->ConvertToContiguousBuffer(&buffer));
            DWORD length = 0;
            check(buffer->GetCurrentLength(&length));
            if (length % 2 || clip.pcm.size() + length / 2 > 256 * 1024 * 1024)
                throw std::runtime_error("Custom music too large or invalid PCM");
            size_t begin = clip.pcm.size();
            clip.pcm.resize(begin + length / 2);
            BYTE* bytes = nullptr;
            check(buffer->Lock(&bytes, nullptr, nullptr));
            memcpy(clip.pcm.data() + begin, bytes, length);
            buffer->Unlock();
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
            break;
    }
    if (clip.pcm.empty())
        throw std::runtime_error("Empty custom music");
    return clip;
}
short floatWavSample(float value) {
    if (!std::isfinite(value))
        return 0;
    return static_cast<short>(
        std::clamp(std::lround(std::clamp(value, -1.f, 1.f) * 32768.f), -32768L, 32767L));
}
Clip wav(const char* name) {
    const auto resolved = FrResolveAsset(name);
    name = resolved.c_str();
    std::ifstream f(resolved, std::ios::binary);
    if (!f)
        return {};
    auto u32 = [&]() {
        unsigned n = 0;
        f.read(reinterpret_cast<char*>(&n), 4);
        return n;
    };
    if (u32() != 0x46464952) {
        // Track packs may contain Ogg/MP3 streams with a .wav extension.
        int channels = 0, rate = 0;
        short* pcm = nullptr;
        int count = stb_vorbis_decode_filename(name, &channels, &rate, &pcm);
        if (count > 0 && channels >= 1 && channels <= 2) {
            Clip c;
            c.rate = rate;
            c.channels = channels;
            c.pcm.assign(pcm, pcm + size_t(count) * channels);
            free(pcm);
            return c;
        }
        free(pcm);
        return mediaMusic(name);
    }
    u32();
    if (u32() != 0x45564157)
        throw std::runtime_error(std::string("Not a WAV: ") + name);
    WAVEFORMATEX format{};
    std::vector<unsigned char> raw;
    while (f && raw.empty()) {
        unsigned id = u32(), size = u32();
        if (!f)
            break;
        if (size > 64 * 1024 * 1024)
            throw std::runtime_error("Invalid WAV chunk");
        std::vector<unsigned char> chunk(size);
        f.read(reinterpret_cast<char*>(chunk.data()), size);
        if (!f)
            throw std::runtime_error("Truncated WAV");
        if (size & 1)
            f.get();
        if (id == 0x20746d66 && size >= 16) {
            memcpy(&format, chunk.data(), std::min(size, unsigned(sizeof(format))));
            if (format.wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
                // Extensible WAV stores the actual sample format in a GUID,
                // after valid-bit count and speaker mask. Validate the whole
                // standard GUID suffix rather than accepting only its tag.
                static const unsigned char suffix[] = {0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
                if (size < 40 || format.cbSize < 22 || size < 18u + format.cbSize)
                    throw std::runtime_error(std::string("Truncated extensible WAV format: ") + name);
                unsigned subformat = 0;
                unsigned short validBits = 0;
                memcpy(&subformat, chunk.data() + 24, 4);
                memcpy(&validBits, chunk.data() + 18, 2);
                if (memcmp(chunk.data() + 28, suffix, sizeof(suffix)) ||
                    (subformat != WAVE_FORMAT_PCM && subformat != WAVE_FORMAT_IEEE_FLOAT) || !validBits ||
                    validBits > format.wBitsPerSample ||
                    (subformat == WAVE_FORMAT_IEEE_FLOAT && validBits != format.wBitsPerSample))
                    throw std::runtime_error(std::string("Unsupported extensible WAV format: ") + name);
                format.wFormatTag = static_cast<WORD>(subformat);
            }
        }
        if (id == 0x61746164)
            raw = std::move(chunk);
    }
    const bool floating = format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT && format.wBitsPerSample == 32;
    const bool pcm =
        format.wFormatTag == WAVE_FORMAT_PCM && (format.wBitsPerSample == 8 || format.wBitsPerSample == 16 ||
                                              format.wBitsPerSample == 24 || format.wBitsPerSample == 32);
    if ((!floating && !pcm) || format.nChannels < 1 || format.nChannels > 2 || !format.nSamplesPerSec ||
        raw.empty())
        throw std::runtime_error(std::string("Unsupported WAV: ") + name);
    const unsigned frameBytes = format.nChannels * (format.wBitsPerSample / 8);
    if (format.nBlockAlign != frameBytes || raw.size() % frameBytes)
        throw std::runtime_error(std::string("Invalid WAV sample alignment: ") + name);
    Clip c;
    c.rate = format.nSamplesPerSec;
    c.channels = format.nChannels;
    c.pcm.resize(raw.size() / (format.wBitsPerSample / 8));
    if (floating) {
        for (size_t i = 0; i < c.pcm.size(); ++i) {
            float value;
            memcpy(&value, raw.data() + i * sizeof(float), sizeof(float));
            c.pcm[i] = floatWavSample(value);
        }
    } else if (format.wBitsPerSample == 16)
        memcpy(c.pcm.data(), raw.data(), raw.size());
    else if (format.wBitsPerSample == 24 || format.wBitsPerSample == 32) {
        // Wider integer PCM (some custom tracks): keep the most significant 16 bits.
        const unsigned bytes = format.wBitsPerSample / 8;
        for (size_t i = 0; i < c.pcm.size(); ++i)
            c.pcm[i] = short(raw[i * bytes + bytes - 2] | (raw[i * bytes + bytes - 1] << 8));
    }
    else
        for (size_t i = 0; i < raw.size(); ++i)
            c.pcm[i] = short((int(raw[i]) - 128) * 256);
    return c;
}
} // namespace
struct DesktopAudio::Data {
    struct Voice {
        const Clip* clip;
        double pos;
        bool loop;
        float volume, pan, pitch;
        unsigned id;
        bool paused = false;
        float currentGain = 0, currentPan = 0, currentPitch = 1;
        unsigned age = 0;
        bool stopping = false;
        size_t sampleFrames = 0;
        double rateRatio = 0;
    };
    HWAVEOUT device = nullptr;
    static constexpr unsigned frames = 1024, rate = 44100;
    bool outputMuted = false;
    std::unique_ptr<VorbisMusic> musicStream;
    std::string musicSource;
    std::vector<std::string> redbook;
    size_t redbookIndex = 0;
    bool redbookLoop = true;
    double musicRemaining = -1;
    std::array<std::array<short, frames * 2>, 4> buffers{};
    std::array<WAVEHDR, 4> headers{};
    std::map<std::string, unsigned> customEffects;
    unsigned nextCustomEffect = 65536;
    std::map<unsigned, Clip> effects;
    Clip music;
    std::vector<Voice> voices;
    bool musicPaused = false, effectsPaused = false;
    double musicPos = 0;
    float musicVolume = .5f, effectVolume = 1;
    size_t mixed = 0, played = 0;
    unsigned nextVoice = 1;
    ~Data() {
        if (device) {
            waveOutReset(device);
            for (auto& h : headers)
                if (h.dwFlags & WHDR_PREPARED)
                    waveOutUnprepareHeader(device, &h, sizeof(h));
            waveOutClose(device);
        }
    }
    // One block of lookahead: attenuation starts before a transient reaches
    // the output. Stereo channels share a gain envelope to preserve placement.
    std::array<float, frames * 2> pending{};
    float limiterGain = 1;
    void mix(short* output) {
        std::array<float, frames * 4> signal{};
        std::copy(pending.begin(), pending.end(), signal.begin());
        // These clip properties are constant across all 1024 output samples.
        // Cache them per voice instead of dividing inside the hot sample loop.
        for (auto& v : voices)
            if (!v.sampleFrames) {
                v.sampleFrames = v.clip->pcm.size() / v.clip->channels;
                v.rateRatio = double(v.clip->rate) / rate;
            }
        const Clip& musicClip = musicStream ? musicStream->window : music;
        const size_t musicFrames = musicClip.channels ? musicClip.pcm.size() / musicClip.channels : 0;
        const double musicRatio = double(musicClip.rate) / rate;
        for (unsigned n = 0; n < frames; ++n) {
            float sum[2]{};
            auto sample = [&](const Clip& c, size_t length, double rateRatio, double& pos, bool loop,
                              float volume, float pan, float pitch, float envelope) {
                if (!length)
                    return;
                if (pos >= length || pos < 0) {
                    if (!loop)
                        return;
                    pos = std::fmod(pos, double(length));
                    if (pos < 0) pos += length;
                }
                const long a = long(pos);
                const float t = float(pos - a);
                const double step = rateRatio * pitch;
                // Silent sources must keep their exact playback position, but
                // need no PCM fetches or cubic interpolation. In particular,
                // distant looping ambience can occupy many voices on a track.
                if (volume == 0.f) {
                    pos += step;
                    return;
                }
                // Fade the final output samples, including resampled one-shots.
                if (!loop)
                    envelope *= float(std::min(1.0, (step < 0 ? pos + 1 : length - pos) / (std::max)(std::fabs(step), 0.0001) / 64.0));
                auto indexAt = [&](long index) {
                    if (loop) {
                        index %= long(length);
                        if (index < 0)
                            index += long(length);
                    } else
                        index = std::clamp(index, 0L, long(length) - 1);
                    return index;
                };
                // Interior samples need no wrapping or clamping. Resolve the
                // four neighbours once, shared by both output channels, instead
                // of eight integer divisions per voice and output sample.
                long indices[] = {a - 1, a, a + 1, a + 2};
                if (a < 1 || size_t(a + 2) >= length)
                    for (auto& index : indices)
                        index = indexAt(index);
                float interpolated[2]{};
                for (unsigned ch = 0; ch < c.channels; ++ch) {
                    const float p0 = c.pcm[size_t(indices[0]) * c.channels + ch],
                                p1 = c.pcm[size_t(indices[1]) * c.channels + ch],
                                p2 = c.pcm[size_t(indices[2]) * c.channels + ch],
                                p3 = c.pcm[size_t(indices[3]) * c.channels + ch];
                    interpolated[ch] =
                        p1 +
                        .5f * t *
                            (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
                }
                for (unsigned ch = 0; ch < 2; ++ch) {
                    const unsigned k = std::min(ch, c.channels - 1);
                    const float value = interpolated[k];
                    sum[ch] += value * volume * envelope *
                               (ch == 0 ? 1 - std::max(pan, 0.f) : 1 + std::min(pan, 0.f));
                }
                pos += step;
            };
            if (!musicPaused && musicRemaining != 0) {
                if (musicStream) {
                    musicStream->prepare();
                    sample(musicStream->window, musicFrames, musicRatio, musicStream->position, true,
                           musicVolume, 0, 1, 1);
                } else if (!music.pcm.empty())
                    sample(music, musicFrames, musicRatio, musicPos, true, musicVolume, 0, 1, 1);
                if (musicRemaining > 0)
                    musicRemaining = std::max(0.0, musicRemaining - musicRatio);
            }
            for (auto& v : voices)
                if (!v.paused) {
                    // Smooth live parameter changes instead of jumping at a frame boundary.
                    if (!v.age) {
                        v.currentPan = v.pan;
                        v.currentPitch = v.pitch;
                    }
                    const float target = v.stopping ? 0 : v.volume * effectVolume;
                    v.currentGain += (target - v.currentGain) * .02f;
                    // A zero target otherwise leaves a denormal tail forever.
                    // This is under 4e-8 of one 16-bit PCM unit even at full
                    // scale, and allows the silent-source path to take over.
                    if (target == 0.f && v.currentGain < 1e-12f)
                        v.currentGain = 0.f;
                    v.currentPan += (v.pan - v.currentPan) * .02f;
                    v.currentPitch += (v.pitch - v.currentPitch) * .02f;
                    sample(*v.clip, v.sampleFrames, v.rateRatio, v.pos, v.loop, v.currentGain, v.currentPan,
                           v.currentPitch, std::min(1.f, ++v.age / 64.f));
                }
            for (int ch = 0; ch < 2; ++ch)
                signal[(frames + n) * 2 + ch] = sum[ch];
        }
        std::array<float, frames * 2> envelope{};
        constexpr float ceiling = 30000.f, attackStep = 1.f / 220.f, release = 1.f / (rate * .1f);
        for (unsigned n = 0; n < frames * 2; ++n) {
            const float peak = std::max(std::fabs(signal[n * 2]), std::fabs(signal[n * 2 + 1]));
            envelope[n] = peak > ceiling ? ceiling / peak : 1.f;
        }
        for (int n = int(frames * 2) - 2; n >= 0; --n)
            envelope[n] = std::min(envelope[n], envelope[n + 1] + attackStep);
        for (unsigned n = 0; n < frames; ++n) {
            limiterGain = std::min(envelope[n], limiterGain + (1 - limiterGain) * release);
            for (int ch = 0; ch < 2; ++ch)
                output[n * 2 + ch] = outputMuted ? 0 : short(std::lround(signal[n * 2 + ch] * limiterGain));
        }
        std::copy(signal.begin() + frames * 2, signal.end(), pending.begin());
        voices.erase(std::remove_if(voices.begin(), voices.end(),
                                    [](auto& v) {
                                        return (v.stopping && v.currentGain < .00001f) ||
                                               (!v.loop && (v.pos < 0 || v.pos >= v.clip->pcm.size() / v.clip->channels));
                                    }),
                     voices.end());
        mixed += frames;
    }
};
DesktopAudio* g_DesktopAudio = nullptr;
DesktopAudio::DesktopAudio() : data(new Data) {}
DesktopAudio::~DesktopAudio() = default;
void DesktopAudio::initialize() {
    if (data->device)
        return;
    loadCommonEffects();
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 2;
    fmt.nSamplesPerSec = Data::rate;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = 4;
    fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * 4;
    auto r = waveOutOpen(&data->device, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL);
    if (r != MMSYSERR_NOERROR)
        throw std::runtime_error("Cannot open Windows audio output: " + std::to_string(r));
    for (size_t i = 0; i < data->headers.size(); ++i) {
        auto& h = data->headers[i];
        h.lpData = reinterpret_cast<char*>(data->buffers[i].data());
        h.dwBufferLength = sizeof(data->buffers[i]);
        if (waveOutPrepareHeader(data->device, &h, sizeof(h)))
            throw std::runtime_error("Cannot prepare audio buffer");
    }
}
namespace {
std::vector<std::filesystem::path> musicFiles(const std::filesystem::path& path) {
    std::vector<std::filesystem::path> files;
    if (!std::filesystem::is_directory(path)) {
        if (std::filesystem::is_regular_file(path))
            files.push_back(path);
        return files;
    }
    for (const auto& entry : std::filesystem::directory_iterator(path)) {
        if (!entry.is_regular_file())
            continue;
        auto ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char ch) { return char(std::tolower(ch)); });
        if (ext == ".ogg" || ext == ".mp3" || ext == ".wav" || ext == ".flac" || ext == ".wma" ||
            ext == ".m4a" || ext == ".aac")
            files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    return files;
}
Clip decodeMusic(const std::string& path) {
    int channels = 0, rate = 0;
    short* pcm = nullptr;
    int count = stb_vorbis_decode_filename(path.c_str(), &channels, &rate, &pcm);
    Clip clip;
    if (count > 0 && channels >= 1 && channels <= 2) {
        clip.rate = rate;
        clip.channels = channels;
        clip.pcm.assign(pcm, pcm + size_t(count) * channels);
        free(pcm);
    } else {
        free(pcm);
        clip = mediaMusic(path.c_str());
    }
    if (std::none_of(clip.pcm.begin(), clip.pcm.end(), [](short s) { return s != 0; }))
        throw std::runtime_error("Decoded music is silent");
    return clip;
}
} // namespace
void DesktopAudio::playMusic(const char* path) {
    data->redbook.clear();
    data->musicRemaining = -1;
    const auto resolved = FrResolveAsset(path);
    const auto files = musicFiles(resolved);
    if (files.empty())
        throw std::runtime_error("No playable music files: " + resolved);
    const size_t first = files.size() > 1 ? size_t(rand()) % files.size() : 0;
    for (size_t attempt = 0; attempt < files.size(); ++attempt) {
        const auto selected = files[(first + attempt) % files.size()].string();
        try {
            if (auto stream = openVorbisMusic(selected.c_str())) {
                printf("Music streaming: %s (%u Hz, %u channels, %zu PCM bytes)\n", selected.c_str(),
                       stream->window.rate, stream->window.channels,
                       stream->window.pcm.size() * sizeof(short));
                data->musicStream = std::move(stream);
                data->music = {};
                data->musicPos = 0;
                data->musicSource = selected;
                return;
            }
            auto clip = decodeMusic(selected);
            printf("Music decoded: %s (%u Hz, %u channels)\n", selected.c_str(), clip.rate, clip.channels);
            data->musicStream.reset();
            data->music = std::move(clip);
            data->musicPos = 0;
            data->musicSource = selected;
            return;
        } catch (const std::exception& error) {
            fprintf(stderr, "Music skipped: %s: %s\n", selected.c_str(), error.what());
        }
    }
    throw std::runtime_error("No decodable music files: " + resolved);
}
const char* DesktopAudio::musicSource() const {
    return data->musicSource.c_str();
}
void DesktopAudio::stopMusic() {
    data->redbook.clear();
    data->musicStream.reset();
    data->music = {};
    data->musicPos = 0;
    data->musicRemaining = 0;
    data->musicSource.clear();
}
bool DesktopAudio::playRedbook(int first, int last, bool loop, bool randomStart) {
    stopMusic();
    // INF indices are zero-based: 0 is track02, 11/12 are cup jingles,
    // and 13 is credits. Never mix those into an unrelated race range.
    if (first < 0 || last < first || last > 13)
        return false;
    std::vector<std::string> files;
    for (int track = first; track <= last; ++track) {
        char base[80];
        sprintf_s(base, "redbook/track%02d", track + 2);
        for (const char* ext : {".ogg", ".mp3", ".flac", ".wav", ".wma", ".m4a", ".aac"}) {
            const std::string path = std::string(base) + ext;
            if (std::filesystem::is_regular_file(path)) {
                files.push_back(path);
                break;
            }
        }
    }
    if (files.empty())
        return false;
    const size_t start = randomStart ? size_t(rand()) % files.size() : 0;
    for (size_t attempt = 0; attempt < files.size(); ++attempt) {
        const size_t index = (start + attempt) % files.size();
        try {
            playMusic(files[index].c_str());
            data->musicRemaining = data->musicStream
                                       ? stb_vorbis_stream_length_in_samples(data->musicStream->decoder.get())
                                       : data->music.pcm.size() / data->music.channels;
            if (data->musicRemaining <= 0)
                throw std::runtime_error("Empty redbook track");
            data->redbook = std::move(files);
            data->redbookIndex = index;
            data->redbookLoop = loop;
            return true;
        } catch (const std::exception& error) {
            fprintf(stderr, "[WARNING] Redbook track skipped: %s\n", error.what());
        }
    }
    stopMusic();
    return false;
}
void DesktopAudio::advanceMusic() {
    if (data->musicPaused || data->musicRemaining != 0 || data->redbook.empty())
        return;
    auto files = std::move(data->redbook);
    const bool loop = data->redbookLoop;
    size_t index = data->redbookIndex;
    for (size_t attempt = 0; attempt < files.size(); ++attempt) {
        if (++index == files.size()) {
            if (!loop) {
                stopMusic();
                return;
            }
            index = 0;
        }
        try {
            playMusic(files[index].c_str());
            data->musicRemaining = data->musicStream
                                       ? stb_vorbis_stream_length_in_samples(data->musicStream->decoder.get())
                                       : data->music.pcm.size() / data->music.channels;
            if (data->musicRemaining <= 0)
                throw std::runtime_error("Empty redbook track");
            data->redbook = std::move(files);
            data->redbookIndex = index;
            data->redbookLoop = loop;
            return;
        } catch (const std::exception& error) {
            fprintf(stderr, "[WARNING] Redbook track skipped: %s\n", error.what());
        }
    }
    stopMusic();
}
static void TestLongOggStream() {
    const char* path = "levels/schoolstunt/custom/music/Liveset.ogg";
    for (bool nearEnd : {false, true}) {
        int error = 0;
        auto* source = stb_vorbis_open_filename(path, &error, nullptr);
        if (!source)
            throw std::runtime_error("Cannot open long Ogg fixture");
        const auto length = stb_vorbis_stream_length_in_samples(source);
        if (nearEnd && !stb_vorbis_seek(source, length - 300)) {
            stb_vorbis_close(source);
            throw std::runtime_error("Cannot seek Ogg tail");
        }
        VorbisMusic stream(source);
        std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> reference(
            stb_vorbis_open_filename(path, &error, nullptr), stb_vorbis_close);
        if (!reference)
            throw std::runtime_error("Cannot open Ogg reference");
        if (nearEnd)
            stb_vorbis_seek(reference.get(), length - 300);
        bool audible = false;
        for (int block = 0; block < 24; ++block) {
            std::array<short, 2048> expected{};
            int filled = 0;
            while (filled < 1024) {
                int n = stb_vorbis_get_samples_short_interleaved(
                    reference.get(), 2, expected.data() + filled * 2, (1024 - filled) * 2);
                if (!n) {
                    if (!stb_vorbis_seek_start(reference.get()))
                        throw std::runtime_error("Cannot loop reference");
                    continue;
                }
                filled += n;
            }
            for (int i = 0; i < 1024; ++i) {
                stream.prepare();
                const size_t frame = size_t(stream.position);
                for (int ch = 0; ch < 2; ++ch) {
                    const auto value = stream.window.pcm[frame * 2 + ch];
                    audible |= value != 0;
                    if (value != expected[i * 2 + ch])
                        throw std::runtime_error("Stream dropped/repeated PCM across refill or loop");
                }
                stream.position += 1;
            }
        }
        if (!audible || stream.window.pcm.size() != 16384)
            throw std::runtime_error("Long music is silent or buffer is unbounded");
    }
    puts("PASS long Ogg: bounded 32 KiB PCM window, exact refill and end-to-start continuity");
}
void FrTestMusicDirectory() {
    TestLongOggStream();
    {
        const char* path = "levels/skires/blizzard.ogg";
        auto stream = openVorbisMusic(path);
        if (!stream || stream->compressed.empty())
            throw std::runtime_error("Skires multiplexed Vorbis track not selected");
        const auto length = stb_vorbis_stream_length_in_samples(stream->decoder.get());
        if (length < 1000 || !stb_vorbis_seek(stream->decoder.get(), length - 300))
            throw std::runtime_error("Skires audio seek failed");
        std::vector<short> samples(1024 * stream->window.channels), start(724 * stream->window.channels);
        stream->fill(samples.data(), 1024);
        if (!stb_vorbis_seek_start(stream->decoder.get()))
            throw std::runtime_error("Skires audio rewind failed");
        stream->fill(start.data(), 724);
        if (!std::equal(start.begin(), start.end(), samples.begin() + 300 * stream->window.channels))
            throw std::runtime_error("Skires audio loop discontinuity");
        if (std::none_of(stream->window.pcm.begin(), stream->window.pcm.end(),
                         [](short s) { return s != 0; }))
            throw std::runtime_error("Skires audio is silent");
        DesktopAudio audio;
        audio.playMusic(path);
        puts("PASS Skires multiplexed Theora/Vorbis: audio selection, decoding, seek and exact loop");
    }
    const char* path = "music/io/trance/trider";
    auto files = musicFiles(path);
    if (files.size() != 6)
        throw std::runtime_error("White Rose music fixture changed");
    DesktopAudio audio;
    for (const auto& file : files)
        audio.playMusic(file.string().c_str());
    audio.playMusic(path);
    if (!musicFiles("build/nonexistent-music-folder").empty())
        throw std::runtime_error("Missing music path accepted");
    printf("PASS music directory: all six Ogg/MP3 tracks decoded, folder selection successful\n");
}

unsigned DesktopAudio::playEffect(unsigned effect, bool loop, float volume, float pan) {
    auto i = data->effects.find(effect);
    if (i == data->effects.end() || i->second.pcm.empty() || !i->second.rate || !i->second.channels)
        return 0;
    if (data->voices.size() >= 256)
        return 0;
    unsigned id = data->nextVoice++;
    data->voices.push_back({&i->second, 0, loop, volume, std::clamp(pan, -1.f, 1.f), 1, id});
    ++data->played;
    return id;
}
void DesktopAudio::update() {
    advanceMusic();
    if (!data->device)
        return;
    for (size_t i = 0; i < data->headers.size(); ++i) {
        auto& h = data->headers[i];
        if (!(h.dwFlags & WHDR_INQUEUE)) {
            advanceMusic();
            data->mix(data->buffers[i].data());
            if (waveOutWrite(data->device, &h, sizeof(h)))
                throw std::runtime_error("Audio submission failed");
        }
    }
}
void DesktopAudio::setMusicVolume(float v) {
    data->musicVolume = std::clamp(v, 0.f, 1.f);
}
void DesktopAudio::setEffectsVolume(float v) {
    data->effectVolume = std::clamp(v, 0.f, 1.f);
}
void DesktopAudio::setOutputMuted(bool muted) {
    data->outputMuted = muted;
}
size_t DesktopAudio::mixedFrames() const {
    return data->mixed;
}
size_t DesktopAudio::effectCount() const {
    return data->played;
}

void DesktopAudio::pauseMusic(bool paused) {
    data->musicPaused = paused;
}

void DesktopAudio::stopEffect(unsigned id) {
    for (auto& v : data->voices)
        if (v.id == id)
            v.stopping = true;
}
void DesktopAudio::changeEffect(unsigned id, float volume, float pan, float pitch) {
    for (auto& v : data->voices)
        if (v.id == id) {
            v.volume = std::clamp(volume, 0.f, 1.f);
            v.pan = std::clamp(pan, -1.f, 1.f);
            v.pitch = std::isfinite(pitch) ? std::copysign(std::clamp(std::fabs(pitch), .05f, 32.f), pitch) : 1.f;
            if (!v.age && v.pitch < 0 && v.pos == 0)
                v.pos = double(v.clip->pcm.size() / v.clip->channels) - 1;
        }
}
void DesktopAudio::stopEffects() {
    data->voices.clear();
}
void DesktopAudio::pauseEffects(bool paused) {
    data->effectsPaused = paused;
    for (auto& v : data->voices)
        v.paused = paused;
}
bool DesktopAudio::effectActive(unsigned id) const {
    for (const auto& v : data->voices)
        if (v.id == id)
            return !v.stopping;
    return false;
}
unsigned DesktopAudio::loadCustomEffect(const char* path, unsigned fallback) {
    if (!path || !*path)
        return fallback;
    const std::string key = FrResolveAsset(path);
    const auto found = data->customEffects.find(key);
    if (found != data->customEffects.end())
        return found->second ? found->second : fallback;
    try {
        Clip clip = wav(path);
        const unsigned id = data->nextCustomEffect++;
        data->effects.emplace(id, std::move(clip));
        data->customEffects.emplace(key, id);
        return id;
    } catch (const std::exception& e) {
        fprintf(stderr, "Custom car sound %s: %s; using default sound\n", path, e.what());
        data->customEffects.emplace(key, 0);
        return fallback;
    }
}
void DesktopAudio::unloadCustomEffect(unsigned effect) {
    if (!effect) return;
    auto found = data->effects.find(effect);
    if (found == data->effects.end()) return;
    const auto* clip = &found->second;
    data->voices.erase(std::remove_if(data->voices.begin(), data->voices.end(),
        [clip](const Data::Voice& voice) { return voice.clip == clip; }), data->voices.end());
    for (auto it = data->customEffects.begin(); it != data->customEffects.end();) {
        if (it->second == effect) it = data->customEffects.erase(it);
        else ++it;
    }
    data->effects.erase(found);
}
unsigned DesktopAudio::effectRate(unsigned effect) const {
    const auto i = data->effects.find(effect);
    return i == data->effects.end() || !i->second.rate ? 44100 : i->second.rate;
}
DesktopAudio::EffectState DesktopAudio::effectState(unsigned id) const {
    for (const auto& v : data->voices)
        if (v.id == id)
            return {v.volume, v.pan, v.pitch, v.pos};
    throw std::runtime_error("Inactive audio voice");
}
void DesktopAudio::loadLevelEffects(const char*) {
    // PC tracks can mix objects from every original level. Stop voices before
    // replacing their clips, then load the global catalog with track overrides.
    stopEffects();
    loadCommonEffects();
}

void DesktopAudio::loadCommonEffects() {
    // Bank-qualified IDs never alias another object on a custom track.
    data->effects.insert_or_assign(42 + EFFECT_market_aircond1, wav("wavs/market/aircond1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_market_cabnhum2, wav("wavs/market/cabnhum2.wav"));
    data->effects.insert_or_assign(42 + EFFECT_market_carpark, wav("wavs/market/carpark.wav"));
    data->effects.insert_or_assign(42 + EFFECT_market_carton, wav("wavs/market/carton.wav"));
    data->effects.insert_or_assign(42 + EFFECT_market_freezer1, wav("wavs/market/freezer1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_market_iceyarea, wav("wavs/market/iceyarea.wav"));
    data->effects.insert_or_assign(42 + EFFECT_market_sdrsclos, wav("wavs/market/sdrsclos.wav"));
    data->effects.insert_or_assign(42 + EFFECT_market_sdrsopen, wav("wavs/market/sdrsopen.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ship_intamb1, wav("wavs/ship/intamb1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ship_seagulls, wav("wavs/ship/seagulls.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ship_shiphorn, wav("wavs/ship/shiphorn.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ship_strmrain, wav("wavs/ship/strmrain.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ship_thunder1, wav("wavs/ship/thunder1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ship_wash, wav("wavs/ship/wash.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ghost_bats, wav("wavs/ghost/bats.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ghost_coyote1, wav("wavs/ghost/coyote1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ghost_eagle1, wav("wavs/ghost/eagle1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ghost_minedrip, wav("wavs/ghost/minedrip.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ghost_rattler, wav("wavs/ghost/rattler.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ghost_townbell, wav("wavs/ghost/townbell.wav"));
    data->effects.insert_or_assign(42 + EFFECT_ghost_tumbweed, wav("wavs/ghost/tumbweed.wav"));
    data->effects.insert_or_assign(42 + EFFECT_museum_alarm2, wav("wavs/muse/alarm2.wav"));
    data->effects.insert_or_assign(42 + EFFECT_museum_escalate, wav("wavs/muse/escalate.wav"));
    data->effects.insert_or_assign(42 + EFFECT_museum_largdoor, wav("wavs/muse/largdoor.wav"));
    data->effects.insert_or_assign(42 + EFFECT_museum_laserhum, wav("wavs/muse/laserhum.wav"));
    data->effects.insert_or_assign(42 + EFFECT_museum_museumam, wav("wavs/muse/museumam.wav"));
    data->effects.insert_or_assign(42 + EFFECT_museum_rotating, wav("wavs/muse/rotating.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_animal1, wav("wavs/garden/animal1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_animal2, wav("wavs/garden/animal2.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_animal3, wav("wavs/garden/animal3.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_animal4, wav("wavs/garden/animal4.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_stream, wav("wavs/garden/stream.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_tropics1, wav("wavs/garden/tropics2.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_tropics2, wav("wavs/garden/tropics3.wav"));
    data->effects.insert_or_assign(42 + EFFECT_garden_tropics3, wav("wavs/garden/tropics4.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_arcade, wav("wavs/toy/arcade.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_copter, wav("wavs/toy/copter.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_creak, wav("wavs/toy/creak.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_dragon, wav("wavs/toy/dragon.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_piano, wav("wavs/toy/piano.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_plane, wav("wavs/toy/plane.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_toybrick, wav("wavs/toy/toybrick.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_train, wav("wavs/toy/train.wav"));
    data->effects.insert_or_assign(42 + EFFECT_toy_whistle, wav("wavs/toy/whistle.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_basketball, wav("wavs/hood/basketball.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_birds1, wav("wavs/hood/birds1.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_birds2, wav("wavs/hood/birds2.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_birds3, wav("wavs/hood/birds3.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_cityamb2, wav("wavs/hood/cityamb2.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_digger, wav("wavs/hood/digger.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_dogbark, wav("wavs/hood/dogbark.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_kids, wav("wavs/hood/kids.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_lawnmower, wav("wavs/hood/lawnmower.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_roadcone, wav("wavs/hood/roadcone.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_sprink, wav("wavs/hood/sprink.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_hoodstream, wav("wavs/hood/stream.wav"));
    data->effects.insert_or_assign(42 + EFFECT_hood_tv, wav("wavs/hood/tv.wav"));

    // Common effects follow the original engine sounds_common.sdf index order.
    data->effects.insert_or_assign(0, wav("wavs/wbombhit.wav"));
    data->effects.insert_or_assign(1, wav("wavs/ball.wav"));
    data->effects.insert_or_assign(2, wav("wavs/balldrop.wav"));
    data->effects.insert_or_assign(3, wav("wavs/beachball.wav"));
    data->effects.insert_or_assign(4, wav("wavs/bottle.wav"));
    data->effects.insert_or_assign(5, wav("wavs/boxslide.wav"));
    data->effects.insert_or_assign(6, wav("wavs/clockwrk.wav"));
    data->effects.insert_or_assign(7, wav("wavs/countdown.wav"));
    data->effects.insert_or_assign(8, wav("wavs/electro.wav"));
    data->effects.insert_or_assign(9, wav("wavs/electrozap.wav"));
    data->effects.insert_or_assign(10, wav("wavs/firebang.wav"));
    data->effects.insert_or_assign(11, wav("wavs/firefire.wav"));
    data->effects.insert_or_assign(12, wav("wavs/fuse.wav"));
    data->effects.insert_or_assign(13, wav("wavs/hit1.wav"));
    data->effects.insert_or_assign(14, wav("wavs/hit2.wav"));
    data->effects.insert_or_assign(15, wav("wavs/honka.wav"));
    data->effects.insert_or_assign(16, wav("wavs/honkgood.wav"));
    data->effects.insert_or_assign(17, wav("wavs/lightflk.wav"));
    data->effects.insert_or_assign(18, wav("wavs/menuleftright.wav"));
    data->effects.insert_or_assign(19, wav("wavs/menunext.wav"));
    data->effects.insert_or_assign(20, wav("wavs/menuprev.wav"));
    data->effects.insert_or_assign(21, wav("wavs/menuupdown.wav"));
    data->effects.insert_or_assign(22, wav("wavs/moto.wav"));
    data->effects.insert_or_assign(23, wav("wavs/oildrop.wav"));
    data->effects.insert_or_assign(24, wav("wavs/petrol.wav"));
    data->effects.insert_or_assign(25, wav("wavs/pickgen.wav"));
    data->effects.insert_or_assign(26, wav("wavs/pickup.wav"));
    data->effects.insert_or_assign(27, wav("wavs/puttbang.wav"));
    data->effects.insert_or_assign(28, wav("wavs/scrape.wav"));
    data->effects.insert_or_assign(29, wav("wavs/servo.wav"));
    data->effects.insert_or_assign(30, wav("wavs/shock.wav"));
    data->effects.insert_or_assign(31, wav("wavs/shockfire.wav"));
    data->effects.insert_or_assign(32, wav("wavs/skid_normal.wav"));
    data->effects.insert_or_assign(33, wav("wavs/skid_rough.wav"));
    data->effects.insert_or_assign(34, wav("wavs/splash.wav"));
    data->effects.insert_or_assign(35, wav("wavs/starfire.wav"));
    data->effects.insert_or_assign(36, wav("wavs/turbo.wav"));
    data->effects.insert_or_assign(37, wav("wavs/tvstatic.wav"));
    data->effects.insert_or_assign(38, wav("wavs/ufo.wav"));
    data->effects.insert_or_assign(39, wav("wavs/wbomb.wav"));
    data->effects.insert_or_assign(40, wav("wavs/wbombbounce.wav"));
    data->effects.insert_or_assign(41, wav("wavs/wbombfire.wav"));
    data->effects.insert_or_assign(
        FV_SOUND_SPRINKLER,
        wav("wavs/hood/sprink.wav")); // Shared PC sprinkler: used by both neighbourhood and garden.
    data->effects.insert_or_assign(
        FV_SOUND_COPTER,
        wav("wavs/toy/copter.wav")); // The copter object is also used on custom tracks.
    // PC ambient-object indices are global, unlike engine's per-level banks.
    const char* ambient[] = {"hood/birds1",       "hood/dogbark",      "hood/kids",
                             "hood/tv",           "hood/lawnmower",    "hood/digger",
                             "hood/birds2",       "hood/birds3",       "toy/arcade",
                             "hood/stream",       "garden/tropics2",   "garden/tropics3",
                             "garden/tropics4",   "muse/museumam",     "market/aircond1",
                             "market/cabnhum2",   "market/carpark",    "market/freezer1",
                             "market/iceyarea",   "muse/escalate",     "muse/rotating",
                             "muse/largdoor",     "garden/stream",     "ghost/coyote1",
                             "ghost/bats",        "ghost/eagle1",      "ghost/minedrip",
                             "ghost/rattler",     "ship/intamb1",      "ship/seagulls",
                             "ship/shiphorn",     "ship/thunder1",     "ship/strmrain",
                             "ship/wash",         "garden/animal1",    "garden/animal2",
                             "garden/animal3",    "garden/animal4",    "hood/cityamb2",
                             "ghost/townbell",    "roof/traffic_mush", "roof/helicopter_loop",
                             "roof/siren_loop",   "roof/wind_loop",    "roof/steamhiss_loop",
                             "roof/electric_hum", "roof/telemetry",    "roof/air_con"};
    for (unsigned i = 0; i < sizeof(ambient) / sizeof(*ambient); ++i) {
        const auto path = std::string("wavs/") + ambient[i] + ".wav";
        // Expanded ambient banks (e.g. Rooftops) are optional on original PC installs.
        if (std::filesystem::is_regular_file(FrResolveAsset(path.c_str())))
            data->effects.insert_or_assign(FV_SOUND_PC_AMBIENT + i, wav(path.c_str()));
    }
}

// Offline regression: these samples are never submitted to an audio device.
void DesktopAudio::testMixer() {
    auto require = [](bool ok, const char* message) {
        if (!ok)
            throw std::runtime_error(message);
    };
    {
        DesktopAudio audio;
        std::array<short, Data::frames * 2> block{};
        require(audio.playRedbook(1, 3, true, false), "Redbook range missing");
        require(std::string(audio.musicSource()).find("track03.ogg") != std::string::npos,
                "Redbook zero-based mapping failed");
        for (const char* expected : {"track04.ogg", "track05.ogg", "track03.ogg"}) {
            audio.data->musicRemaining = 1;
            audio.data->mix(block.data());
            audio.advanceMusic();
            require(std::string(audio.musicSource()).find(expected) != std::string::npos,
                    "Redbook did not advance/wrap within range");
        }
        audio.pauseMusic(true);
        audio.data->musicRemaining = 1;
        audio.data->mix(block.data());
        audio.advanceMusic();
        require(audio.data->musicRemaining == 1, "Paused redbook advanced");
        audio.pauseMusic(false);
        require(audio.playRedbook(11, 11, false, false), "Cup victory music missing");
        require(std::string(audio.musicSource()).find("track13.ogg") != std::string::npos,
                "Cup track mapping failed");
        audio.data->musicRemaining = 1;
        audio.data->mix(block.data());
        audio.advanceMusic();
        require(audio.data->redbook.empty() && audio.data->musicRemaining == 0, "One-shot cup music looped");
        require(!audio.playRedbook(-1, -1) && !audio.playRedbook(4, 1) && !audio.playRedbook(0, 14),
                "Invalid redbook range accepted");
        require(audio.playRedbook(4, 9), "Random redbook start failed");
        require(audio.data->redbook.size() == 6 && audio.data->redbookIndex < 6,
                "Random redbook escaped configured range");
        audio.playMusic("redbook/track02.ogg");
        require(audio.data->redbook.empty() && audio.data->musicRemaining < 0,
                "Custom music retained old redbook playlist");
        puts("PASS redbook mapping, ordered advance, range wrap, pause, one-shot, random bounds and source "
             "replacement");
    }
    require(floatWavSample(0) == 0 && floatWavSample(.5f) == 16384 && floatWavSample(-.5f) == -16384 &&
                floatWavSample(1) == 32767 && floatWavSample(-1) == -32768 && floatWavSample(2) == 32767 &&
                floatWavSample(-2) == -32768,
            "Float WAV conversion clips or scales incorrectly");
    const Clip ryu = wav("cars/ryu/glow.wav");
    require(ryu.rate == 48000 && ryu.channels == 1 && ryu.pcm.size() == 372800,
            "Ryu float WAV metadata or sample count changed");
    require(std::any_of(ryu.pcm.begin(), ryu.pcm.end(), [](short v) { return v > 1000 || v < -1000; }),
            "Ryu float WAV is silent");
    DesktopAudio custom;
    const unsigned customId = custom.loadCustomEffect("D:\\cars\\ryu\\glow.wav", 22);
    require(customId != 22 && custom.effectRate(customId) == 48000 &&
                custom.loadCustomEffect("D:\\cars\\ryu\\glow.wav", 22) == customId,
            "Ryu engine sound fell back or was not cached");
    puts("PASS Ryu 32-bit float WAV: decoded, audible samples, custom engine selection and cache");
    const Clip rain = wav("levels/roofchaseredux/custom/strmrain.wav");
    require(rain.rate == 48000 && rain.channels == 2 && rain.pcm.size() == 658132,
            "Roof Chase Redux extensible WAV metadata or sample count changed");
    require(rain.pcm[0] == 3072 && rain.pcm[1] == 3072 && rain.pcm[2] == 4352,
            "Extensible PCM samples decoded incorrectly");
    puts("PASS Roof Chase Redux extensible WAV: stereo PCM samples, rate and complete stream");
    std::array<short, Data::frames * 2> out{};
    Clip constant;
    constant.rate = 44100;
    constant.channels = 1;
    constant.pcm.assign(8192, 1000);
    // Silent looping sources must resume at exactly the same sample and pitch
    // as a fully mixed source, including after crossing the loop boundary.
    Data silent, audible;
    silent.voices.push_back({&constant, 8100, true, 0, .3f, 1.25f, 1});
    audible.voices.push_back({&constant, 8100, true, 1, .3f, 1.25f, 1});
    for (int block = 0; block < 12; ++block) {
        silent.mix(out.data());
        for (short value : out) require(value == 0, "Silent source produced audio");
        audible.mix(out.data());
        require(silent.voices[0].pos == audible.voices[0].pos &&
                    silent.voices[0].age == audible.voices[0].age,
                "Silent source lost playback position or envelope age");
    }
    silent.voices[0].volume = 1;
    audible.voices[0].currentGain = 0;
    audible.pending.fill(0);
    std::array<short, Data::frames * 2> resumed{};
    for (int block = 0; block < 3; ++block) {
        silent.mix(resumed.data());
        audible.mix(out.data());
        require(resumed == out, "Silent source resume differs from reference mixer");
    }
    silent.voices[0].volume = 0;
    for (int block = 0; block < 8; ++block) silent.mix(out.data());
    require(silent.voices[0].currentGain == 0.f, "Inaudible voice kept a denormal gain tail");
    Data quiet;
    quiet.voices.push_back({&constant, 0, true, 1, 0, 1, 1});
    quiet.mix(out.data());
    quiet.mix(out.data());
    quiet.mix(out.data());
    require(out.back() == 1000, "Mixer attenuates quiet audio");
    quiet.voices[0].stopping = true;
    quiet.mix(out.data());
    quiet.mix(out.data());
    int jump = 0;
    for (size_t i = 2; i < out.size(); i += 2)
        jump = std::max(jump, std::abs(int(out[i]) - out[i - 2]));
    require(jump < 30 && std::abs(int(out.back())) < 2, "Voice stop is discontinuous");
    for (const char* path : {"wavs/toy/piano.wav", "wavs/firebang.wav",
                             "wavs/splash.wav", "wavs/wbombhit.wav"}) {
        Clip clip = wav(path);
        Data mix;
        for (unsigned i = 0; i < 12; ++i)
            mix.voices.push_back({&clip, 0, false, 1, -.25f, (12000.f + i * 800) / 22050.f, i + 1});
        int peak = 0;
        float rawPeak = 0;
        bool limited = false;
        for (int block = 0; block < 200; ++block) {
            mix.mix(out.data());
            for (float v : mix.pending)
                rawPeak = std::max(rawPeak, std::fabs(v));
            for (short v : out)
                peak = std::max(peak, std::abs(int(v)));
            limited |= mix.limiterGain < .99f;
        }
        require(rawPeak > 32767 && limited, "Overload fixture did not exercise limiting");
        require(peak <= 30000 && peak > 10000, "Mixer clips or silences overlapping effects");
        require(mix.voices.empty(), "One-shot voices did not finish");
        printf("Mixer overload verified: %s raw=%.0f output=%d\n", path, rawPeak, peak);
    }
    Data pitch;
    for (float speed : {.25f, .5f, 2.f, 4.f, -2.f, -16.f}) {
        Data transport;
        const double start = speed < 0 ? 20000 : 0;
        transport.voices.push_back({&constant, start, true, 1, 0, speed, 1});
        transport.mix(out.data());
        const double length = double(constant.pcm.size() / constant.channels);
        double expected = std::fmod(start + speed * Data::frames, length);
        if (expected < 0) expected += length;
        double actual = std::fmod(transport.voices[0].pos, length);
        if (actual < 0) actual += length;
        require(std::fabs(actual - expected) < .001, "Replay resampling speed or reverse wrapping is wrong");
    }
    Data reverseEnd;
    reverseEnd.voices.push_back({&constant, 200, false, 1, 0, -2.f, 1});
    reverseEnd.mix(out.data());
    require(reverseEnd.voices.empty(), "Reverse one-shot did not finish at its beginning");
    pitch.voices.push_back({&constant, 0, true, 1, 0, .5f, 1});
    pitch.mix(out.data());
    require(std::fabs(pitch.voices[0].pos - 512) < .001, "Initial pitch glides from an incorrect frequency");
    pitch.outputMuted = true;
    pitch.mix(out.data());
    require(std::all_of(out.begin(), out.end(), [](short v) { return v == 0; }),
            "Muted mixer emitted samples");
    printf("Audio mixer regression passed (offline, no sound output)\n");
}

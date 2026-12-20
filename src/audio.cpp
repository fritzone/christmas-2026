#include "audio.h"

#include <windows.h>

#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mmsystem.h>
#include <shlwapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

// The MF stream selector is a signed enum used where a DWORD is wanted.
namespace {
constexpr DWORD kFirstAudioStream =
    static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
}

namespace {

// Releases a COM pointer and nulls it.
template <typename T>
void safeRelease(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

std::string hresultMessage(const char* what, HRESULT hr) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s failed (hr=0x%08lX)", what, static_cast<unsigned long>(hr));
    return buf;
}

// One-pole low-pass coefficient for a given corner frequency.
float onePole(float cutoffHz, unsigned rate) {
    return 1.0f - std::exp(-6.2831853f * cutoffHz / static_cast<float>(rate));
}

void normalise(std::vector<float>& v) {
    float peak = 0.0f;
    for (float x : v) peak = std::max(peak, x);
    if (peak <= 1e-6f) return;
    const float inv = 1.0f / peak;
    for (float& x : v) x *= inv;
}

}  // namespace

AudioPlayer::~AudioPlayer() { stop(); }

bool AudioPlayer::decode(const void* data, std::size_t bytes, std::string& error) {
    if (!data || bytes == 0) {
        error = "no audio data";
        return false;
    }

    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool comOwned = SUCCEEDED(hr);
    if (hr == RPC_E_CHANGED_MODE) hr = S_OK;  // someone else already picked a mode
    if (FAILED(hr)) {
        error = hresultMessage("CoInitializeEx", hr);
        return false;
    }

    hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(hr)) {
        error = hresultMessage("MFStartup", hr);
        if (comOwned) CoUninitialize();
        return false;
    }

    IStream* memStream = SHCreateMemStream(static_cast<const BYTE*>(data),
                                           static_cast<UINT>(bytes));
    IMFByteStream* byteStream = nullptr;
    IMFSourceReader* reader = nullptr;
    IMFMediaType* wanted = nullptr;
    IMFMediaType* actual = nullptr;
    bool ok = false;

    do {
        if (!memStream) {
            error = "SHCreateMemStream failed";
            break;
        }
        hr = MFCreateMFByteStreamOnStream(memStream, &byteStream);
        if (FAILED(hr)) { error = hresultMessage("MFCreateMFByteStreamOnStream", hr); break; }

        hr = MFCreateSourceReaderFromByteStream(byteStream, nullptr, &reader);
        if (FAILED(hr)) { error = hresultMessage("MFCreateSourceReaderFromByteStream", hr); break; }

        // Ask the reader for plain PCM; it inserts the decoder for us.
        hr = MFCreateMediaType(&wanted);
        if (FAILED(hr)) { error = hresultMessage("MFCreateMediaType", hr); break; }
        wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        wanted->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        hr = reader->SetCurrentMediaType(kFirstAudioStream, nullptr, wanted);
        if (FAILED(hr)) { error = hresultMessage("SetCurrentMediaType(PCM)", hr); break; }

        hr = reader->GetCurrentMediaType(kFirstAudioStream, &actual);
        if (FAILED(hr)) { error = hresultMessage("GetCurrentMediaType", hr); break; }

        UINT32 rate = 44100, channels = 2, bits = 16;
        actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate);
        actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels);
        actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits);
        if (bits != 16) {
            error = "decoder returned " + std::to_string(bits) + "-bit audio, expected 16";
            break;
        }
        sampleRate_ = rate;
        channels_ = channels;

        // Rough reserve so the appends below do not keep reallocating.
        pcm_.clear();
        pcm_.reserve(static_cast<std::size_t>(rate) * channels * 300);

        for (;;) {
            DWORD flags = 0;
            IMFSample* sample = nullptr;
            hr = reader->ReadSample(kFirstAudioStream, 0, nullptr, &flags,
                                    nullptr, &sample);
            if (FAILED(hr)) { error = hresultMessage("ReadSample", hr); break; }
            if (flags & MF_SOURCE_READERF_ENDOFSTREAM) { safeRelease(sample); ok = true; break; }
            if (!sample) continue;  // a gap, keep going

            IMFMediaBuffer* buffer = nullptr;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)) && buffer) {
                BYTE* raw = nullptr;
                DWORD len = 0;
                if (SUCCEEDED(buffer->Lock(&raw, nullptr, &len)) && raw) {
                    const std::size_t count = len / sizeof(std::int16_t);
                    const std::int16_t* src = reinterpret_cast<const std::int16_t*>(raw);
                    pcm_.insert(pcm_.end(), src, src + count);
                    buffer->Unlock();
                }
            }
            safeRelease(buffer);
            safeRelease(sample);
        }
    } while (false);

    safeRelease(actual);
    safeRelease(wanted);
    safeRelease(reader);
    safeRelease(byteStream);
    safeRelease(memStream);
    MFShutdown();
    if (comOwned) CoUninitialize();

    if (!ok || pcm_.empty()) {
        if (error.empty()) error = "decoded no audio";
        pcm_.clear();
        return false;
    }

    const std::size_t frames = pcm_.size() / channels_;
    duration_ = static_cast<double>(frames) / static_cast<double>(sampleRate_);

    // ---- loudness envelopes, computed once ------------------------------
    const std::size_t buckets =
        static_cast<std::size_t>(duration_ * kEnvelopeHz) + 2;
    envLevel_.assign(buckets, 0.0f);
    envBass_.assign(buckets, 0.0f);
    envTreble_.assign(buckets, 0.0f);
    std::vector<std::uint32_t> counts(buckets, 0);

    const float aBass = onePole(160.0f, sampleRate_);
    const float aTreble = onePole(3500.0f, sampleRate_);
    float lp1 = 0.0f, lp2 = 0.0f, lpT = 0.0f;
    const float framesPerBucket = static_cast<float>(sampleRate_) / kEnvelopeHz;

    for (std::size_t f = 0; f < frames; ++f) {
        float mono = 0.0f;
        for (unsigned c = 0; c < channels_; ++c) {
            mono += static_cast<float>(pcm_[f * channels_ + c]);
        }
        mono *= (1.0f / 32768.0f) / static_cast<float>(channels_);

        lp1 += aBass * (mono - lp1);
        lp2 += aBass * (lp1 - lp2);     // two poles for a steeper skirt
        lpT += aTreble * (mono - lpT);
        const float high = mono - lpT;

        const std::size_t b =
            std::min(buckets - 1, static_cast<std::size_t>(static_cast<float>(f) / framesPerBucket));
        envLevel_[b] += mono * mono;
        envBass_[b] += lp2 * lp2;
        envTreble_[b] += high * high;
        ++counts[b];
    }
    for (std::size_t b = 0; b < buckets; ++b) {
        const float inv = counts[b] ? 1.0f / static_cast<float>(counts[b]) : 0.0f;
        envLevel_[b] = std::sqrt(envLevel_[b] * inv);
        envBass_[b] = std::sqrt(envBass_[b] * inv);
        envTreble_[b] = std::sqrt(envTreble_[b] * inv);
    }
    normalise(envLevel_);
    normalise(envBass_);
    normalise(envTreble_);

    // A slow follower of the bass; the difference is the beat punch.
    envBassSlow_.assign(buckets, 0.0f);
    float slow = 0.0f;
    for (std::size_t b = 0; b < buckets; ++b) {
        const float rate = (envBass_[b] > slow) ? 0.08f : 0.015f;
        slow += rate * (envBass_[b] - slow);
        envBassSlow_[b] = slow;
    }
    return true;
}

bool AudioPlayer::start(double fromSeconds) {
    if (pcm_.empty() || device_) return false;

    const std::size_t totalFrames = pcm_.size() / channels_;
    std::size_t frame = 0;
    if (fromSeconds > 0.0) {
        const double f = fromSeconds * static_cast<double>(sampleRate_);
        frame = (f >= static_cast<double>(totalFrames)) ? totalFrames
                                                        : static_cast<std::size_t>(f);
    }
    if (frame >= totalFrames) return false;   // nothing of the song is left

    WAVEFORMATEX fmt = {};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = static_cast<WORD>(channels_);
    fmt.nSamplesPerSec = sampleRate_;
    fmt.wBitsPerSample = 16;
    fmt.nBlockAlign = static_cast<WORD>(channels_ * 2);
    fmt.nAvgBytesPerSec = sampleRate_ * fmt.nBlockAlign;

    HWAVEOUT out = nullptr;
    if (waveOutOpen(&out, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        return false;  // no output device; the caller falls back to the wall clock
    }

    // The whole song goes in as a single buffer, so the device itself becomes
    // the clock and there is no streaming callback to keep fed.
    auto* hdr = new WAVEHDR{};
    hdr->lpData = reinterpret_cast<LPSTR>(pcm_.data() + frame * channels_);
    hdr->dwBufferLength =
        static_cast<DWORD>((pcm_.size() - frame * channels_) * sizeof(std::int16_t));
    if (waveOutPrepareHeader(out, hdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR ||
        waveOutWrite(out, hdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        waveOutClose(out);
        delete hdr;
        return false;
    }

    device_ = out;
    header_ = hdr;
    // The device counts from its own buffer, which no longer begins at the
    // beginning of the song.
    startOffset_ = static_cast<double>(frame) / static_cast<double>(sampleRate_);
    return true;
}

void AudioPlayer::stop() {
    if (!device_) return;
    auto out = static_cast<HWAVEOUT>(device_);
    auto* hdr = static_cast<WAVEHDR*>(header_);
    waveOutReset(out);
    if (hdr) {
        waveOutUnprepareHeader(out, hdr, sizeof(WAVEHDR));
        delete hdr;
    }
    waveOutClose(out);
    device_ = nullptr;
    header_ = nullptr;
}

double AudioPlayer::position() const {
    if (!device_) return 0.0;
    MMTIME mt = {};
    mt.wType = TIME_SAMPLES;
    if (waveOutGetPosition(static_cast<HWAVEOUT>(device_), &mt, sizeof(mt)) != MMSYSERR_NOERROR) {
        return 0.0;
    }
    if (mt.wType != TIME_SAMPLES) return 0.0;
    return startOffset_ + static_cast<double>(mt.u.sample) / static_cast<double>(sampleRate_);
}

float AudioPlayer::sampleEnvelope(const std::vector<float>& env, double t) const {
    if (env.empty()) return 0.0f;
    const double x = t * kEnvelopeHz;
    if (x <= 0.0) return env.front();
    const std::size_t i = static_cast<std::size_t>(x);
    if (i + 1 >= env.size()) return env.back();
    const float f = static_cast<float>(x - static_cast<double>(i));
    return env[i] + (env[i + 1] - env[i]) * f;
}

float AudioPlayer::level(double t) const { return sampleEnvelope(envLevel_, t); }
float AudioPlayer::bass(double t) const { return sampleEnvelope(envBass_, t); }
float AudioPlayer::treble(double t) const { return sampleEnvelope(envTreble_, t); }

float AudioPlayer::pulse(double t) const {
    const float now = sampleEnvelope(envBass_, t);
    const float slow = sampleEnvelope(envBassSlow_, t);
    return std::clamp((now - slow) * 2.6f, 0.0f, 1.0f);
}

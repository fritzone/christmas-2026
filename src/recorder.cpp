#include "recorder.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <codecapi.h>
#include <icodecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

constexpr long long kHns = 10000000LL;   // 100ns units in a second

std::string hrText(const char* what, HRESULT hr) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s failed (0x%08lX)", what, static_cast<unsigned long>(hr));
    return buf;
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

}  // namespace

Recorder::~Recorder() {
    std::string ignored;
    end(ignored);
}

bool Recorder::begin(const std::string& path, int width, int height, int fps, int kbps,
                     unsigned sampleRate, unsigned channels, std::string& err) {
    if (width <= 0 || height <= 0 || fps <= 0) {
        err = "bad recording size or frame rate";
        return false;
    }
    // H.264 wants even dimensions.
    width_ = width & ~1;
    height_ = height & ~1;
    fps_ = fps;
    sampleRate_ = sampleRate;
    channels_ = channels;
    hasAudio_ = sampleRate > 0 && channels > 0;

    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(hr)) {
        err = hrText("MFStartup", hr);
        return false;
    }
    mfStarted_ = true;

    IMFSinkWriter* writer = nullptr;
    IMFAttributes* attr = nullptr;
    if (SUCCEEDED(MFCreateAttributes(&attr, 1))) {
        // Let the encoder use hardware when the driver offers one.
        attr->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, 1);
    }
    hr = MFCreateSinkWriterFromURL(widen(path).c_str(), nullptr, attr, &writer);
    if (attr) attr->Release();
    if (FAILED(hr)) {
        err = hrText("MFCreateSinkWriterFromURL", hr) + " -- is the path writable?";
        return false;
    }
    writer_ = writer;

    // ---------------------------------------------------------- video ------
    IMFMediaType* outType = nullptr;
    hr = MFCreateMediaType(&outType);
    if (SUCCEEDED(hr)) {
        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        outType->SetUINT32(MF_MT_AVG_BITRATE, static_cast<UINT32>(kbps) * 1000u);
        outType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        MFSetAttributeSize(outType, MF_MT_FRAME_SIZE, static_cast<UINT32>(width_),
                           static_cast<UINT32>(height_));
        MFSetAttributeRatio(outType, MF_MT_FRAME_RATE, static_cast<UINT32>(fps_), 1);
        MFSetAttributeRatio(outType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        // Baseline-plus: High profile is what every site expects now.
        outType->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        hr = writer->AddStream(outType, &videoStream_);
        outType->Release();
    }
    if (FAILED(hr)) {
        err = hrText("AddStream(H.264)", hr);
        return false;
    }

    IMFMediaType* inType = nullptr;
    hr = MFCreateMediaType(&inType);
    if (SUCCEEDED(hr)) {
        inType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        inType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        inType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        MFSetAttributeSize(inType, MF_MT_FRAME_SIZE, static_cast<UINT32>(width_),
                           static_cast<UINT32>(height_));
        MFSetAttributeRatio(inType, MF_MT_FRAME_RATE, static_cast<UINT32>(fps_), 1);
        MFSetAttributeRatio(inType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        hr = writer->SetInputMediaType(videoStream_, inType, nullptr);
        inType->Release();
    }
    if (FAILED(hr)) {
        err = hrText("SetInputMediaType(RGB32)", hr);
        return false;
    }

    // ---------------------------------------------------------- audio ------
    if (hasAudio_) {
        IMFMediaType* aOut = nullptr;
        hr = MFCreateMediaType(&aOut);
        if (SUCCEEDED(hr)) {
            aOut->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            aOut->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
            aOut->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            aOut->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate_);
            aOut->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels_);
            aOut->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);   // 192 kbps
            hr = writer->AddStream(aOut, &audioStream_);
            aOut->Release();
        }
        if (FAILED(hr)) {
            err = hrText("AddStream(AAC)", hr) +
                  " -- the AAC encoder takes 44100 or 48000 Hz, 1 or 2 channels";
            return false;
        }

        IMFMediaType* aIn = nullptr;
        hr = MFCreateMediaType(&aIn);
        if (SUCCEEDED(hr)) {
            aIn->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            aIn->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            aIn->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            aIn->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate_);
            aIn->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, channels_);
            aIn->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, channels_ * 2);
            aIn->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, sampleRate_ * channels_ * 2);
            aIn->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, 1);
            hr = writer->SetInputMediaType(audioStream_, aIn, nullptr);
            aIn->Release();
        }
        if (FAILED(hr)) {
            err = hrText("SetInputMediaType(PCM)", hr);
            return false;
        }
    }

    // The software H.264 encoder defaults to a quality-first search that
    // costs a few hundred milliseconds a frame at 1080p. This is an offline
    // render of a scene that is mostly smooth gradient, so trade some of that
    // search for speed and give the bitrate back instead.
    {
        ICodecAPI* codec = nullptr;
        if (SUCCEEDED(writer->GetServiceForStream(videoStream_, GUID_NULL, IID_PPV_ARGS(&codec)))) {
            VARIANT v;
            VariantInit(&v);
            v.vt = VT_UI4;
            v.ulVal = 25;   // 0 fastest, 100 slowest
            codec->SetValue(&CODECAPI_AVEncCommonQualityVsSpeed, &v);
            v.ulVal = eAVEncCommonRateControlMode_UnconstrainedVBR;
            codec->SetValue(&CODECAPI_AVEncCommonRateControlMode, &v);
            v.ulVal = static_cast<ULONG>(fps_) * 2;   // a keyframe every two seconds
            codec->SetValue(&CODECAPI_AVEncMPVGOPSize, &v);
            VariantClear(&v);
            codec->Release();
        }
    }

    hr = writer->BeginWriting();
    if (FAILED(hr)) {
        err = hrText("BeginWriting", hr);
        return false;
    }
    started_ = true;
    return true;
}

bool Recorder::writeVideo(const unsigned char* bgra, std::string& err) {
    if (!started_) {
        err = "recorder not started";
        return false;
    }
    auto* writer = static_cast<IMFSinkWriter*>(writer_);

    const DWORD bytes = static_cast<DWORD>(width_) * static_cast<DWORD>(height_) * 4;
    IMFMediaBuffer* buffer = nullptr;
    HRESULT hr = MFCreateMemoryBuffer(bytes, &buffer);
    if (FAILED(hr)) {
        err = hrText("MFCreateMemoryBuffer", hr);
        return false;
    }

    BYTE* dst = nullptr;
    hr = buffer->Lock(&dst, nullptr, nullptr);
    if (SUCCEEDED(hr)) {
        // A positive stride is bottom-up for RGB32, which is exactly how
        // glReadPixels hands the frame over, so the rows go straight across.
        hr = MFCopyImage(dst, width_ * 4, bgra, width_ * 4,
                         static_cast<DWORD>(width_) * 4, static_cast<DWORD>(height_));
        buffer->Unlock();
    }
    if (SUCCEEDED(hr)) hr = buffer->SetCurrentLength(bytes);
    if (FAILED(hr)) {
        buffer->Release();
        err = hrText("filling the frame buffer", hr);
        return false;
    }

    IMFSample* sample = nullptr;
    hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer);
    if (SUCCEEDED(hr)) hr = sample->SetSampleTime(videoTime_);
    if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(kHns / fps_);
    if (SUCCEEDED(hr)) hr = writer->WriteSample(videoStream_, sample);
    if (sample) sample->Release();
    buffer->Release();
    if (FAILED(hr)) {
        err = hrText("WriteSample(video)", hr);
        return false;
    }
    videoTime_ += kHns / fps_;
    return true;
}

bool Recorder::writeAudio(const std::int16_t* samples, std::size_t frames, std::string& err) {
    if (!started_ || !hasAudio_ || frames == 0) return true;
    auto* writer = static_cast<IMFSinkWriter*>(writer_);

    const DWORD bytes = static_cast<DWORD>(frames * channels_ * sizeof(std::int16_t));
    IMFMediaBuffer* buffer = nullptr;
    HRESULT hr = MFCreateMemoryBuffer(bytes, &buffer);
    if (FAILED(hr)) {
        err = hrText("MFCreateMemoryBuffer(audio)", hr);
        return false;
    }
    BYTE* dst = nullptr;
    hr = buffer->Lock(&dst, nullptr, nullptr);
    if (SUCCEEDED(hr)) {
        std::memcpy(dst, samples, bytes);
        buffer->Unlock();
    }
    if (SUCCEEDED(hr)) hr = buffer->SetCurrentLength(bytes);

    IMFSample* sample = nullptr;
    if (SUCCEEDED(hr)) hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer);
    if (SUCCEEDED(hr)) hr = sample->SetSampleTime(audioTime_);
    const long long dur = static_cast<long long>(frames) * kHns / sampleRate_;
    if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(dur);
    if (SUCCEEDED(hr)) hr = writer->WriteSample(audioStream_, sample);
    if (sample) sample->Release();
    buffer->Release();
    if (FAILED(hr)) {
        err = hrText("WriteSample(audio)", hr);
        return false;
    }
    audioTime_ += dur;
    return true;
}

bool Recorder::end(std::string& err) {
    bool ok = true;
    if (writer_) {
        auto* writer = static_cast<IMFSinkWriter*>(writer_);
        if (started_) {
            const HRESULT hr = writer->Finalize();
            if (FAILED(hr)) {
                err = hrText("Finalize", hr);
                ok = false;
            }
        }
        writer->Release();
        writer_ = nullptr;
    }
    started_ = false;
    if (mfStarted_) {
        MFShutdown();
        mfStarted_ = false;
    }
    return ok;
}

double Recorder::seconds() const {
    return static_cast<double>(videoTime_) / static_cast<double>(kHns);
}

// MP3 playback with a sample-accurate clock, built on Windows built-ins:
// Media Foundation decodes the file (straight out of memory, no temp file) and
// waveOut plays the decoded PCM. waveOutGetPosition then gives a playback
// position good enough to hang lyric timing off.
//
// Decoding also precomputes loudness envelopes so the visuals can react to the
// music without doing any DSP per frame.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class AudioPlayer {
public:
    AudioPlayer() = default;
    ~AudioPlayer();
    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;

    // Decodes an MP3 held in memory to 16-bit PCM. Returns false and fills
    // `error` if Media Foundation cannot handle it.
    bool decode(const void* data, std::size_t bytes, std::string& error);

    // Hands the whole decoded buffer to the audio device. Harmless to call
    // when there is no output device; the show then runs on the wall clock.
    // Begins playback `fromSeconds` into the song. The whole song is one
    // buffer in memory, so this is just where the device is pointed.
    bool start(double fromSeconds = 0.0);
    void stop();

    bool decoded() const { return !pcm_.empty(); }
    bool playing() const { return device_ != nullptr; }
    double duration() const { return duration_; }
    unsigned sampleRate() const { return sampleRate_; }
    unsigned channels() const { return channels_; }

    // The decoded song, interleaved 16-bit. Used when writing the soundtrack
    // into a recording rather than playing it.
    const std::int16_t* samples() const { return pcm_.data(); }
    std::size_t frameCount() const { return channels_ ? pcm_.size() / channels_ : 0; }

    // Seconds since playback began, straight from the audio device.
    double position() const;

    // ---- precomputed, normalised to roughly 0..1 --------------------------
    float level(double t) const;   // overall loudness
    float bass(double t) const;    // below ~160 Hz
    float treble(double t) const;  // above ~3.5 kHz
    // How far the bass is above its own running average: a usable beat punch.
    float pulse(double t) const;

private:
    float sampleEnvelope(const std::vector<float>& env, double t) const;

    std::vector<std::int16_t> pcm_;
    unsigned sampleRate_ = 44100;
    unsigned channels_ = 2;
    double duration_ = 0.0;

    // Envelopes at kEnvelopeHz, indexed by time.
    static constexpr int kEnvelopeHz = 100;
    std::vector<float> envLevel_, envBass_, envTreble_, envBassSlow_;

    void* device_ = nullptr;   // HWAVEOUT
    double startOffset_ = 0.0;  // where in the song the device was started
    void* header_ = nullptr;   // WAVEHDR*
};

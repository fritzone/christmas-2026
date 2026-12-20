// Writes an MP4 (H.264 video, AAC audio) straight from the renderer, using
// the Media Foundation sink writer that ships with Windows. The project
// already depends on Media Foundation to decode the song, so this adds no
// third-party code and no external tool.
//
// The point of recording this way rather than capturing the screen is that
// nothing about the result depends on what the machine can draw in real time:
// frames are produced one at a time at an exact timestep, so the file is
// smooth at any resolution, and nothing drawn over the window by a capture
// tool or a driver overlay can end up in it.
#pragma once

#include <cstdint>
#include <string>

class Recorder {
public:
    ~Recorder();
    Recorder() = default;
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // `kbps` is the video bitrate. Audio may be left out by passing 0 for the
    // sample rate. Returns false with a message in `err`.
    bool begin(const std::string& path, int width, int height, int fps, int kbps,
               unsigned sampleRate, unsigned channels, std::string& err);

    // One frame of 8-bit BGRA, bottom row first -- the order glReadPixels
    // hands back, and the one Media Foundation calls a positive stride.
    bool writeVideo(const unsigned char* bgra, std::string& err);

    // Interleaved 16-bit PCM for the frames belonging to this moment of the
    // film. Call once per video frame, in step.
    bool writeAudio(const std::int16_t* samples, std::size_t frames, std::string& err);

    // Finishes the file. Safe to call twice.
    bool end(std::string& err);

    double seconds() const;   // of video written so far

private:
    void* writer_ = nullptr;   // IMFSinkWriter*
    unsigned long videoStream_ = 0;
    unsigned long audioStream_ = 0;
    bool hasAudio_ = false;
    bool started_ = false;
    bool mfStarted_ = false;
    int width_ = 0, height_ = 0, fps_ = 30;
    long long videoTime_ = 0;   // in 100ns units
    long long audioTime_ = 0;
    unsigned sampleRate_ = 0, channels_ = 0;
};

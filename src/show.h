// The music-video timeline: lyric timing, a scripted cinematic camera, and the
// audio-reactive parameters the renderer consumes.
#pragma once

#include <string>
#include <vector>

#include "math3d.h"
#include "renderer.h"

// The scenes of the nativity play acted out in the fog behind the forest.
// Must match the BACKDROP_* constants in sky.frag.
enum Backdrop {
    kBackdropStarry = 0,   // the night sky alone, under the great star
    kBackdropAnnunciation,
    kBackdropJourney,
    kBackdropStable,
    kBackdropShepherds,
    kBackdropMagi,
    kBackdropAdoration,
};

// The closing card. Not sung, so it is never part of an .lrc and never
// tapped; it comes up once the lyrics have scrolled away.
inline constexpr const char* kFinaleText = "Merry Christmas 2026";

struct ShowLine {
    std::string text;
    double start = 0.0;
    double end = 0.0;
    bool finale = false;   // the closing card, held and shown larger
    int stanza = 0;
    int backdrop = kBackdropStarry;
};

class Show {
public:
    // `lyrics` is the raw embedded text; blank lines separate stanzas and are
    // used to pace the automatic timing.
    void build(const std::string& lyrics, double songDuration, float treeHeight);

    // The nativity play in the fog behind the forest. Off leaves the starry
    // night in place for the whole show. Takes effect on the next build().
    void setNativity(bool on) { nativity_ = on; }

    // Slides every line by `seconds`, for correcting a timing that is
    // uniformly early or late.
    void shiftTimings(double seconds);

    // Replaces the automatic timings with an .lrc file, if it parses and has a
    // usable number of entries. Returns false and leaves timings alone if not.
    bool applyLrc(const std::string& lrc);
    // Serialises the current timings as an .lrc file.
    std::string toLrc() const;
    // Used by the tap-sync mode: set the start of line `index` to `t`.
    void setLineStart(std::size_t index, double t);

    std::size_t lineCount() const { return lines_.size(); }
    // The lines that are actually sung: everything but the closing card.
    // This is what an .lrc times and what --sync taps.
    std::size_t sungCount() const { return sungCount_; }
    const ShowLine& line(std::size_t i) const { return lines_[i]; }

    // Enough slots to fill the height of the frame; lines fade out well
    // before they reach the top, so this is a ceiling rather than a look.
    static constexpr int kMaxVisible = 9;

    struct Visible {
        std::size_t index = 0;
        float slot = 0.0f;     // 0 = newest and in place, rising with age;
                               // between -1 and 0 while a new line arrives
        float cover = 0.0f;    // 0 = crisp, 1 = completely filled in by snow
        float opacity = 1.0f;
    };

    // The lines currently on the snow, newest first. Returns how many.
    int visibleLines(double t, Visible* out, int maxOut) const;

    // The scripted camera for this moment. Deliberately independent of the
    // music: the picture drifts, it never reacts on a beat.
    Camera camera(double t, float aspect) const;

    // Which backdrop the sky should show, as a crossfade between two of them.
    void backdrop(double t, int& from, int& to, float& mix) const;

    // How far into the closing card we are: 0 while the song is playing,
    // rising to 1 once the lyrics have gone. Drives the card's opacity and
    // the defocus of the scene behind it.
    float finale(double t) const;

    // How much snow has settled on the closing card. Deliberately slower than
    // the fade-in, so the card goes on catching snow after it has arrived.
    float finaleSnow(double t) const;

    double duration() const { return duration_; }

    // When the show is over: the closing card has been up a while and the
    // music has long stopped. What a recording runs to.
    double endTime() const;

private:
    void rebuildBackdrops();
    // When the lyric column begins clearing itself out of the frame.
    double outroStart() const;
    // Hands the nativity scenes out across the song, or leaves every line on
    // the starry night when the play is switched off.
    void assignBackdrops();

    std::vector<ShowLine> lines_;
    std::size_t sungCount_ = 0;
    double lineSpan_ = 3.5;   // the usual time one line holds the bottom slot
    bool nativity_ = false;
    // When the backdrop changes, and to what. Built from the stanzas.
    std::vector<std::pair<double, int>> backdropChanges_;
    double duration_ = 0.0;
    float treeHeight_ = 4.5f;
};

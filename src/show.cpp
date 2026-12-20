#include "show.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

using namespace m3;

namespace {

// One camera move. Times are fractions of the song so the script stretches to
// whatever length the music happens to be.
struct Shot {
    float t0, t1;
    float yaw0, yaw1;
    float pitch0, pitch1;
    float dist0, dist1;      // multiples of tree height
    float target0, target1;  // look-at height, fraction of tree height
};

// Establish, circle, move in on the decorations, rise to the star, fall back,
// look up from below, circle again, pull away for the finish.
const Shot kShots[] = {
    {0.00f, 0.11f,  0.40f,  0.75f,  0.40f, 0.24f,  3.30f, 2.15f,  0.52f, 0.50f},
    {0.11f, 0.26f,  0.75f,  2.05f,  0.24f, 0.15f,  2.15f, 1.85f,  0.50f, 0.50f},
    {0.26f, 0.39f,  2.05f,  2.75f,  0.15f, 0.10f,  1.85f, 0.95f,  0.50f, 0.44f},
    {0.39f, 0.51f,  2.75f,  3.55f,  0.10f, 0.34f,  0.95f, 1.45f,  0.44f, 0.90f},
    {0.51f, 0.64f,  3.55f,  2.40f,  0.34f, 0.26f,  1.45f, 2.70f,  0.90f, 0.55f},
    {0.64f, 0.78f,  2.40f,  1.35f,  0.26f,-0.04f,  2.70f, 1.15f,  0.55f, 0.26f},
    {0.78f, 0.91f,  1.35f,  2.55f, -0.04f, 0.20f,  1.15f, 1.75f,  0.26f, 0.52f},
    {0.91f, 1.01f,  2.55f,  3.10f,  0.20f, 0.33f,  1.75f, 3.40f,  0.52f, 0.56f},
};
constexpr int kShotCount = static_cast<int>(sizeof(kShots) / sizeof(kShots[0]));

float ease(float x) {
    x = clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> out;
    std::string current;
    for (char c : text) {
        if (c == '\n') {
            out.push_back(current);
            current.clear();
        } else if (c != '\r') {
            current.push_back(c);
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

// The play, in order. The verses are spread across these rather than one
// scene per stanza: the lyrics carry no stanza markers once they have been
// timed by ear, so the breaks are found in the timings instead.
const int kPlayScenes[] = {
    kBackdropStarry,
    kBackdropAnnunciation,
    kBackdropJourney,
    kBackdropStable,
    kBackdropShepherds,
    kBackdropMagi,
    kBackdropAdoration,
};
constexpr int kPlaySceneCount =
    static_cast<int>(sizeof(kPlayScenes) / sizeof(kPlayScenes[0]));

// A gap longer than this much of the usual line spacing ends a verse.
constexpr double kStanzaGapFactor = 1.6;

// How far left of centre the tree is framed, as a fraction of the frame
// width, to keep it clear of the lyric column on the right.
constexpr float kTreeOffscreen = 0.15f;

// Slots a line rises through before it has faded out altogether.
constexpr float kBurySlots = 5.6f;

// The lyrics start clearing this long before the music stops. They leave at
// the pace they arrived at -- one slot per line -- so the end of the song
// looks like the rest of it rather than a scroll being yanked away.
constexpr double kOutroLead = 5.0;
// How far the column has to have risen before the card comes up: far enough
// that what is left of the lyrics has faded out near the top of the frame.
constexpr double kFinaleSlots = 4.6;
// The card fades in over this long, once the lyrics are on their way out.
constexpr double kFinaleFade = 3.5;

// How long the fog takes to carry one scene away and bring the next in.
constexpr double kBackdropFade = 6.0;
// The scene has fully changed by the time the first line of the stanza lands.
constexpr double kBackdropLead = 4.0;

std::string trim(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return {};
    const std::size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}

}  // namespace

void Show::build(const std::string& lyrics, double songDuration, float treeHeight) {
    lines_.clear();
    duration_ = songDuration > 1.0 ? songDuration : 1.0;
    treeHeight_ = treeHeight;

    // Parse into lines, remembering where the stanza breaks fall so the pacing
    // can breathe between verses.
    std::vector<std::string> text;
    std::vector<float> weightBefore;  // extra pause ahead of this line
    std::vector<int> stanzaOf;
    float pending = 0.0f;
    int stanza = 0;
    bool stanzaHasContent = false;
    for (const std::string& raw : splitLines(lyrics)) {
        const std::string t = trim(raw);
        if (t.empty()) {
            pending += 0.7f;  // a stanza break is worth most of a line
            if (stanzaHasContent) {
                ++stanza;
                stanzaHasContent = false;
            }
            continue;
        }
        text.push_back(t);
        weightBefore.push_back(pending);
        stanzaOf.push_back(stanza);
        stanzaHasContent = true;
        pending = 0.0f;
    }
    if (text.empty()) return;

    // A guess only. Nothing in the audio says when the singing starts as
    // opposed to the band, so a song with a long instrumental introduction
    // is wrong here by the length of that introduction. --sync writes the
    // real timings and --offset nudges these.
    const double intro = std::min(14.0, duration_ * 0.09);
    const double tail = std::min(13.0, duration_ * 0.09);
    const double singing = std::max(1.0, duration_ - intro - tail);

    double units = 0.0;
    for (std::size_t i = 0; i < text.size(); ++i) units += 1.0 + weightBefore[i];
    const double perUnit = singing / std::max(1.0, units);

    double cursor = intro;
    lines_.reserve(text.size() + 1);
    for (std::size_t i = 0; i < text.size(); ++i) {
        cursor += weightBefore[i] * perUnit;
        ShowLine line;
        line.text = text[i];
        line.start = cursor;
        line.end = cursor + perUnit;
        line.stanza = stanzaOf[i];
        lines_.push_back(line);
        cursor = line.end;
    }
    sungCount_ = lines_.size();
    lineSpan_ = perUnit;

    // The closing card is the program's own line, not one of the lyrics, so
    // it is never timed by an .lrc and never tapped.
    ShowLine card;
    card.text = kFinaleText;
    card.finale = true;
    card.start = outroStart();
    card.end = duration_ + 30.0;
    card.stanza = stanzaOf.empty() ? 0 : stanzaOf.back();
    lines_.push_back(card);

    assignBackdrops();
}

// Where the lyric column starts clearing itself out of the frame: once the
// last line has had its turn on screen, and never long before the music ends.
double Show::outroStart() const {
    if (sungCount_ == 0) return duration_;
    return std::max(lines_[sungCount_ - 1].start + lineSpan_, duration_ - kOutroLead);
}

float Show::finale(double t) const {
    // The card waits for the lyrics to be most of the way gone.
    const double from = outroStart() + kFinaleSlots * lineSpan_;
    return ease(clampf(static_cast<float>((t - from) / kFinaleFade), 0.0f, 1.0f));
}

double Show::endTime() const {
    // The card, fully arrived, held long enough to read twice over.
    return outroStart() + kFinaleSlots * lineSpan_ + kFinaleFade + 8.0;
}

float Show::finaleSnow(double t) const {
    const double from = outroStart() + kFinaleSlots * lineSpan_;
    return clampf(static_cast<float>((t - from) / 26.0), 0.0f, 1.0f) * 0.55f;
}

void Show::assignBackdrops() {
    for (ShowLine& line : lines_) line.backdrop = kBackdropStarry;
    if (nativity_ && sungCount_ > 0) {
        // Verse boundaries live in the timings: a gap noticeably longer than
        // the usual line spacing is a breath between verses. Timed lyrics
        // carry no blank lines, so there is nothing else to go on.
        std::vector<std::size_t> stanzaStart{0};
        for (std::size_t i = 1; i < sungCount_; ++i) {
            if (lines_[i].start - lines_[i - 1].start > lineSpan_ * kStanzaGapFactor) {
                stanzaStart.push_back(i);
            }
        }
        const std::size_t n = stanzaStart.size();
        for (std::size_t k = 0; k < n; ++k) {
            // Spread the play over however many verses there are, always
            // arriving at the adoration for the last of them.
            const int scene =
                (n > 1) ? static_cast<int>(std::lround(static_cast<double>(k) *
                                                       (kPlaySceneCount - 1) / (n - 1)))
                        : 0;
            const std::size_t end = (k + 1 < n) ? stanzaStart[k + 1] : sungCount_;
            for (std::size_t i = stanzaStart[k]; i < end; ++i) {
                lines_[i].backdrop = kPlayScenes[std::min(scene, kPlaySceneCount - 1)];
            }
        }
    }
    // The card holds whatever scene the song ended on, so the fog is still.
    if (sungCount_ > 0 && lines_.size() > sungCount_) {
        lines_.back().backdrop = lines_[sungCount_ - 1].backdrop;
    }
    rebuildBackdrops();
}

void Show::rebuildBackdrops() {
    backdropChanges_.clear();
    if (lines_.empty()) return;
    // The first scene is already in place as the music starts.
    backdropChanges_.emplace_back(0.0, lines_.front().backdrop);
    for (std::size_t i = 1; i < lines_.size(); ++i) {
        if (lines_[i].backdrop == lines_[i - 1].backdrop) continue;
        const double at = std::max(0.0, lines_[i].start - kBackdropLead);
        backdropChanges_.emplace_back(at, lines_[i].backdrop);
    }
}

void Show::backdrop(double t, int& from, int& to, float& mix) const {
    if (backdropChanges_.empty()) {
        from = to = kBackdropStarry;
        mix = 0.0f;
        return;
    }
    std::size_t current = 0;
    for (std::size_t i = 0; i < backdropChanges_.size(); ++i) {
        if (t >= backdropChanges_[i].first) current = i;
    }
    to = backdropChanges_[current].second;
    from = (current > 0) ? backdropChanges_[current - 1].second : to;
    const double since = t - backdropChanges_[current].first;
    mix = static_cast<float>(clampf(static_cast<float>(since / kBackdropFade), 0.0f, 1.0f));
}

void Show::shiftTimings(double seconds) {
    if (seconds == 0.0) return;
    for (std::size_t i = 0; i < sungCount_; ++i) {
        lines_[i].start += seconds;
        lines_[i].end += seconds;
    }
    if (lines_.size() > sungCount_) lines_.back().start = outroStart();
    rebuildBackdrops();
}

bool Show::applyLrc(const std::string& lrc) {
    struct Stamp {
        double t;
        std::string text;
    };
    std::vector<Stamp> stamps;
    for (const std::string& raw : splitLines(lrc)) {
        // [mm:ss.xx] text
        if (raw.size() < 10 || raw[0] != '[') continue;
        const std::size_t close = raw.find(']');
        if (close == std::string::npos) continue;
        const std::string inside = raw.substr(1, close - 1);
        int mm = 0;
        double ss = 0.0;
        if (std::sscanf(inside.c_str(), "%d:%lf", &mm, &ss) != 2) continue;
        stamps.push_back({mm * 60.0 + ss, trim(raw.substr(close + 1))});
    }
    if (stamps.size() != sungCount_) {
        std::fprintf(stderr, "[show] .lrc has %zu entries but the lyrics have %zu; ignoring it\n",
                     stamps.size(), sungCount_);
        return false;
    }
    for (std::size_t i = 0; i < sungCount_; ++i) {
        lines_[i].start = stamps[i].t;
        lines_[i].end = (i + 1 < sungCount_) ? stamps[i + 1].t : duration_ + 6.0;
    }

    // How long a line usually holds the bottom slot, which sets the pace the
    // column scrolls at -- including on the way out. The median ignores the
    // instrumental breaks, which are not the rate anything is sung at.
    if (sungCount_ > 1) {
        std::vector<double> gaps;
        gaps.reserve(sungCount_ - 1);
        for (std::size_t i = 1; i < sungCount_; ++i) {
            gaps.push_back(lines_[i].start - lines_[i - 1].start);
        }
        std::sort(gaps.begin(), gaps.end());
        lineSpan_ = std::max(0.6, gaps[gaps.size() / 2]);
    }
    if (lines_.size() > sungCount_) {
        lines_.back().start = outroStart();
        lines_.back().end = duration_ + 30.0;
    }
    assignBackdrops();
    return true;
}

std::string Show::toLrc() const {
    std::ostringstream out;
    out << "[re:Christmas3D tap-sync]\n";
    // Only the sung lines: the closing card is never tapped.
    for (std::size_t i = 0; i < sungCount_; ++i) {
        const ShowLine& line = lines_[i];
        const int mm = static_cast<int>(line.start / 60.0);
        const double ss = line.start - mm * 60.0;
        char stamp[32];
        std::snprintf(stamp, sizeof(stamp), "[%02d:%05.2f]", mm, ss);
        out << stamp << line.text << "\n";
    }
    return out.str();
}

void Show::setLineStart(std::size_t index, double t) {
    if (index >= sungCount_) return;
    lines_[index].start = t;
    if (index > 0) lines_[index - 1].end = t;
    lines_[index].end = std::max(lines_[index].end, t + 1.0);
    rebuildBackdrops();
}

int Show::visibleLines(double t, Visible* out, int maxOut) const {
    if (sungCount_ == 0 || maxOut <= 0) return 0;

    // The newest sung line. The closing card is not part of the column.
    int newest = -1;
    for (int i = 0; i < static_cast<int>(sungCount_); ++i) {
        if (t >= lines_[i].start) newest = i;
        else break;
    }
    if (newest < 0) return 0;

    // The column rises over the whole gap to the next line, so it is always
    // moving at a steady pace. Doing it over a fixed, shorter time instead
    // makes the column lurch and then sit still, which reads as jumpy, and
    // easing it would make it surge and settle for the same reason.
    const double start = lines_[newest].start;
    const bool last = (newest + 1 >= static_cast<int>(sungCount_));
    const double span =
        std::max(0.6, last ? lineSpan_ : lines_[newest + 1].start - start);
    float rise = clampf(static_cast<float>((t - start) / span), 0.0f, 1.0f);
    const float u = rise;
    if (last) {
        // The song is finishing: hold the last line its usual while, then keep
        // the whole column rising until it has left the frame for the card.
        const double hold = outroStart();
        if (t > hold) {
            rise = 1.0f + static_cast<float>((t - hold) / lineSpan_);
        }
    }

    int count = 0;
    for (int i = newest; i >= 0 && count < maxOut; --i) {
        Visible v;
        v.index = static_cast<std::size_t>(i);
        // The newest line slides in from below as everything above it rises.
        v.slot = static_cast<float>(newest - i) - 1.0f + rise;
        v.cover = clampf(maxf(v.slot, 0.0f) / kBurySlots, 0.0f, 1.0f);
        if (v.cover >= 0.999f) break;   // the snow has taken it
        // Only the newest line is still being pressed in.
        v.opacity = (i == newest) ? ease(clampf(u / 0.22f, 0.0f, 1.0f)) : 1.0f;
        out[count++] = v;
    }
    return count;
}

Camera Show::camera(double t, float aspect) const {
    const float u = static_cast<float>(clampf(static_cast<float>(t / duration_), 0.0f, 1.2f));

    // Find the shot covering this moment (the last one runs past the end).
    const Shot* shot = &kShots[kShotCount - 1];
    for (int i = 0; i < kShotCount; ++i) {
        if (u >= kShots[i].t0 && u < kShots[i].t1) {
            shot = &kShots[i];
            break;
        }
    }
    const float span = maxf(shot->t1 - shot->t0, 1e-4f);
    const float k = ease((u - shot->t0) / span);

    float yaw = lerpf(shot->yaw0, shot->yaw1, k);
    float pitch = lerpf(shot->pitch0, shot->pitch1, k);
    float dist = lerpf(shot->dist0, shot->dist1, k);
    const float targetY = lerpf(shot->target0, shot->target1, k) * treeHeight_;

    // Never completely still, but never abrupt either: a slow drift and a very
    // long breath, so the whole thing moves like a dream rather than a visualiser.
    yaw += static_cast<float>(t) * 0.012f;
    dist *= 1.0f + 0.03f * std::sin(static_cast<float>(t) * 0.085f);
    pitch += 0.012f * std::sin(static_cast<float>(t) * 0.23f);

    Camera cam;
    cam.aspect = aspect;
    cam.fovY = radians(46.0f);
    cam.zNear = 0.06f;
    cam.zFar = 160.0f;

    const Vec3 target{0.0f, targetY, 0.0f};
    const float radius = dist * treeHeight_;
    const Vec3 dir{std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
    cam.position = target + dir * radius;
    cam.position.y = maxf(cam.position.y, 0.14f);

    // Aim a little to the right of the tree so the tree itself sits left of
    // centre, leaving the right of the frame clear for the lyrics.
    const Vec3 toTarget = normalize(target - cam.position);
    const Vec3 side = normalize(cross(toTarget, Vec3{0, 1, 0}));
    const float frameWidthAtTree = 2.0f * radius * std::tan(cam.fovY * 0.5f) * aspect;
    const Vec3 lookTarget = target + side * (kTreeOffscreen * frameWidthAtTree);

    cam.view = lookAt(cam.position, lookTarget, Vec3{0, 1, 0});
    cam.proj = perspective(cam.fovY, cam.aspect, cam.zNear, cam.zFar);
    return cam;
}

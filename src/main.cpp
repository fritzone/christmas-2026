// Christmas3D -- a seed-driven procedural Christmas tree rendered with
// OpenGL 4.6: clustered forward+ lighting, PBR materials, PCF shadow maps,
// compute-shader snowfall, HDR bloom and ACES tone mapping.

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "audio.h"
#include "recorder.h"
#include "gl46.h"
#include "math3d.h"
#include "renderer.h"
#include "resources.h"
#include "show.h"
#include "text.h"
#include "shader.h"
#include "tree.h"
#include "window.h"

using namespace m3;

namespace {

struct Options {
    int width = 1600;
    int height = 900;
    int msaa = 4;
    std::uint64_t seed = 0;
    bool seedGiven = false;
    bool vsync = true;
    std::string screenshotPath;
    int screenshotFrames = 120;
    int theme = -1;            // -1 lets the seed choose
    bool themeGiven = false;   // otherwise the default below is used
    bool opulent = true;       // the full, heavily dressed tree
    std::string recordPath;    // --record writes the whole show to an MP4
    int recordFps = 60;
    int recordKbps = 0;        // 0 picks one from the frame size
    bool freeLook = false; // --free gives the old explore-it-yourself camera
    bool music = true;
    bool tapSync = false;
    bool nativity = false;     // --nativity acts the play out behind the forest
    double lyricOffset = 0.0;  // --offset nudges every line earlier or later
    double startAt = 0.0;      // --at skips into the show, music and all
    std::string fontName = "mathilda";   // the only one embedded
    std::string lrcPath;
    RenderOptions render;  // the --no-* switches below feed straight into this
};

void printUsage() {
    std::printf(
        "Christmas3D -- procedural Christmas tree (OpenGL 4.6)\n\n"
        "Usage: Christmas3D [options]\n"
        "  --seed <n>           Scene seed (default: random from the clock)\n"
        "  --theme <name|n>     Force a decoration theme (default: Winter Frost,\n"
        "                       or 'random' to let the seed choose)\n"
        "  --plain              A sparser tree: fewer ornaments, lighter foliage\n"
        "  --free               Explore with the mouse instead of playing the show\n"
        "  --nativity           Act the nativity play out in the fog behind the forest\n"
        "  --font <name>        Lyric font (only mathilda is built in)\n"
        "  --lrc <file>         Lyric timings to use (default: lyrics.lrc if present)\n"
        "  --sync               Tap SPACE on each line to author lyrics.lrc\n"
        "  --offset <s>         Shift every lyric line (negative = earlier)\n"
        "  --at <s>             Start the show this far in; with --sync, resume\n"
        "                       tapping there and keep the lines already timed\n"
        "  --no-music           Run the show silently on the wall clock\n"
        "  --width <px>         Window width (default 1600)\n"
        "  --height <px>        Window height (default 900)\n"
        "  --msaa <1|2|4|8>     Multisample count (default 4)\n"
        "  --no-vsync           Do not wait for vertical sync\n"
        "  --record <file.mp4>  Render the whole show to an MP4 with sound and exit\n"
        "  --fps <n>            Frame rate of the recording (default 60)\n"
        "  --bitrate <kbps>     Video bitrate (default: from the frame size)\n"
        "  --screenshot <file>  Render offscreen, write a PNG and exit\n"
        "  --frames <n>         Frames to warm up before the screenshot (default 120)\n"
        "  --exposure <f>       Exposure multiplier (default 1.35)\n"
        "  --no-bloom           Disable the bloom pass\n"
        "  --no-snow            Disable the snowfall\n"
        "  --no-shadows         Disable the moonlight shadow map\n"
        "  --no-lights          Turn the tree lights off\n"
        "  --brute-force        Loop over every light instead of using clusters\n"
        "  --help               This text\n"
        "\nThemes\n");
    for (int i = 0; i < themeCount(); ++i) {
        std::printf("  %d  %s\n", i, themeName(i));
    }
}

void printShowControls() {
    std::printf(
        "\nShow controls\n"
        "  Space                Pause / resume\n"
        "  F                    Switch to free-look (and back)\n"
        "  F2                   Save screenshot.png\n"
        "  Esc                  Quit\n\n");
}

std::string exeDir() {
    char exePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string dir(exePath);
    const std::size_t slash = dir.find_last_of("\\/");
    return (slash != std::string::npos) ? dir.substr(0, slash) : std::string(".");
}

// Looks next to the executable and in the source tree for a lyric timing file.
std::string findLrc(const std::string& explicitPath) {
    std::vector<std::string> candidates;
    if (!explicitPath.empty()) candidates.push_back(explicitPath);
    candidates.push_back(exeDir() + "/lyrics.lrc");
#ifdef CHR3D_SOURCE_DIR
    candidates.push_back(std::string(CHR3D_SOURCE_DIR) + "/lyrics.lrc");
#endif
    for (const std::string& c : candidates) {
        std::ifstream f(c, std::ios::binary);
        if (f) return c;
    }
    return {};
}

void printControls() {
    std::printf(
        "\nControls\n"
        "  Left drag / arrows   Orbit          Wheel, W/S    Zoom\n"
        "  Right drag           Raise/lower    Space         Pause time\n"
        "  R                    New random tree\n"
        "  G                    Regenerate the same seed\n"
        "  A                    Toggle the idle auto-orbit\n"
        "  L  T                 Lights on/off, twinkle on/off\n"
        "  B  N  H  C           Bloom, snow, shadows, clustered lighting\n"
        "  [  ]                 Exposure down/up\n"
        "  F2                   Save screenshot.png\n"
        "  F5                   Reload shaders from disk\n"
        "  F1                   Print this help\n"
        "  Esc                  Quit\n\n");
}

bool parseOptions(int argc, char** argv, Options& opts) {
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s requires a value\n", what);
                return nullptr;
            }
            return argv[++i];
        };
        if (arg == "--help" || arg == "-h" || arg == "/?") {
            printUsage();
            return false;
        } else if (arg == "--seed") {
            const char* v = next("--seed");
            if (!v) return false;
            opts.seed = std::strtoull(v, nullptr, 10);
            opts.seedGiven = true;
        } else if (arg == "--width") {
            const char* v = next("--width");
            if (!v) return false;
            opts.width = std::atoi(v);
        } else if (arg == "--height") {
            const char* v = next("--height");
            if (!v) return false;
            opts.height = std::atoi(v);
        } else if (arg == "--msaa") {
            const char* v = next("--msaa");
            if (!v) return false;
            opts.msaa = std::atoi(v);
        } else if (arg == "--plain") {
            opts.opulent = false;
        } else if (arg == "--theme") {
            const char* v = next("--theme");
            if (!v) return false;
            opts.themeGiven = true;
            const std::string want(v);
            if (want == "random" || want == "any" || want == "seed") {
                opts.theme = -1;      // back to letting the seed decide
                continue;
            }
            opts.theme = findTheme(v);
            if (opts.theme < 0) {
                std::fprintf(stderr, "Unknown theme: %s\n", v);
                printUsage();
                return false;
            }
        } else if (arg == "--free") {
            opts.freeLook = true;
        } else if (arg == "--nativity") {
            opts.nativity = true;
        } else if (arg == "--no-music") {
            opts.music = false;
        } else if (arg == "--sync") {
            opts.tapSync = true;
        } else if (arg == "--offset") {
            const char* v = next("--offset");
            if (!v) return false;
            opts.lyricOffset = std::atof(v);
        } else if (arg == "--at") {
            const char* v = next("--at");
            if (!v) return false;
            opts.startAt = std::atof(v);
        } else if (arg == "--font") {
            const char* v = next("--font");
            if (!v) return false;
            opts.fontName = v;
        } else if (arg == "--lrc") {
            const char* v = next("--lrc");
            if (!v) return false;
            opts.lrcPath = v;
        } else if (arg == "--no-vsync") {
            opts.vsync = false;
        } else if (arg == "--no-bloom") {
            opts.render.bloom = false;
        } else if (arg == "--no-snow") {
            opts.render.snow = false;
        } else if (arg == "--no-shadows") {
            opts.render.shadows = false;
        } else if (arg == "--no-lights") {
            opts.render.lightsOn = false;
        } else if (arg == "--brute-force") {
            opts.render.clusteredLighting = false;
        } else if (arg == "--exposure") {
            const char* v = next("--exposure");
            if (!v) return false;
            opts.render.exposure = static_cast<float>(std::atof(v));
        } else if (arg == "--record") {
            const char* v = next("--record");
            if (!v) return false;
            opts.recordPath = v;
        } else if (arg == "--fps") {
            const char* v = next("--fps");
            if (!v) return false;
            opts.recordFps = std::max(1, std::atoi(v));
        } else if (arg == "--bitrate") {
            const char* v = next("--bitrate");
            if (!v) return false;
            opts.recordKbps = std::max(1, std::atoi(v));
        } else if (arg == "--screenshot") {
            const char* v = next("--screenshot");
            if (!v) return false;
            opts.screenshotPath = v;
        } else if (arg == "--frames") {
            const char* v = next("--frames");
            if (!v) return false;
            opts.screenshotFrames = std::atoi(v);
        } else {
            std::fprintf(stderr, "Unknown option: %s\n", arg.c_str());
            printUsage();
            return false;
        }
    }
    opts.width = std::max(320, opts.width);
    opts.height = std::max(240, opts.height);
    if (!opts.recordPath.empty()) {
        // The soundtrack is written into the file, not played at the speaker,
        // and the frames are produced as fast as the machine manages rather
        // than being paced to the display.
        opts.music = false;
        opts.vsync = false;
    }
    // The show opens on Winter Frost unless asked otherwise: it is the theme
    // the whole picture is built around -- blue night, snow, frosted glass.
    if (!opts.themeGiven) {
        const int winter = findTheme("Winter Frost");
        if (winter >= 0) opts.theme = winter;
    }
    return true;
}

// Registers the places shaders may live: next to the exe for a shipped build,
// and the source tree so F5 picks up edits immediately.
void setupShaderPaths() {
    char exePath[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exePath, MAX_PATH);
    std::string dir(exePath);
    const std::size_t slash = dir.find_last_of("\\/");
    if (slash != std::string::npos) dir = dir.substr(0, slash);

    shaders::addSearchPath(dir + "/shaders");
#ifdef CHR3D_SHADER_SOURCE_DIR
    shaders::addSearchPath(CHR3D_SHADER_SOURCE_DIR);
#endif
    shaders::addSearchPath("shaders");
    shaders::addSearchPath(".");
}

std::uint64_t randomSeed() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    std::uint64_t s = static_cast<std::uint64_t>(c.QuadPart);
    s ^= static_cast<std::uint64_t>(GetTickCount64()) * 0x9e3779b97f4a7c15ull;
    s ^= s >> 31;
    return s ? s : 1;
}

// Damped orbit camera.
class OrbitCamera {
public:
    void frameScene(float treeHeight) {
        target_ = {0.0f, treeHeight * 0.50f, 0.0f};
        targetDistance_ = treeHeight * 1.62f;
        distance_ = targetDistance_;
        minDistance_ = treeHeight * 0.55f;
        maxDistance_ = treeHeight * 6.0f;
        height_ = treeHeight;
    }

    void update(const Input& in, float dt, bool allowAutoSpin) {
        bool interacted = false;

        if (in.leftDown && (in.mouseDX != 0.0f || in.mouseDY != 0.0f)) {
            yaw_ -= in.mouseDX * 0.006f;
            pitch_ += in.mouseDY * 0.004f;
            interacted = true;
        }
        if (in.rightDown && in.mouseDY != 0.0f) {
            target_.y = clampf(target_.y - in.mouseDY * 0.01f, 0.0f, height_ * 1.3f);
            interacted = true;
        }
        if (in.wheel != 0.0f) {
            targetDistance_ *= std::pow(0.88f, in.wheel);
            interacted = true;
        }

        const float keySpin = 1.7f * dt;
        if (in.down[VK_LEFT]) { yaw_ += keySpin; interacted = true; }
        if (in.down[VK_RIGHT]) { yaw_ -= keySpin; interacted = true; }
        if (in.down[VK_UP]) { pitch_ += keySpin * 0.6f; interacted = true; }
        if (in.down[VK_DOWN]) { pitch_ -= keySpin * 0.6f; interacted = true; }
        if (in.down['W']) { targetDistance_ *= std::pow(0.3f, dt); interacted = true; }
        if (in.down['S']) { targetDistance_ *= std::pow(3.3f, dt); interacted = true; }

        idleTime_ = interacted ? 0.0f : idleTime_ + dt;
        // Drift back into a slow showcase orbit once the user lets go.
        if (allowAutoSpin && idleTime_ > 2.5f) {
            yaw_ += dt * 0.085f * smoothstepf(2.5f, 5.0f, idleTime_);
        }

        pitch_ = clampf(pitch_, -0.12f, 1.25f);
        targetDistance_ = clampf(targetDistance_, minDistance_, maxDistance_);
        distance_ = lerpf(distance_, targetDistance_, 1.0f - std::exp(-dt * 9.0f));
    }

    Camera toCamera(int width, int height) const {
        Camera cam;
        cam.aspect = static_cast<float>(width) / static_cast<float>(std::max(1, height));
        cam.fovY = radians(48.0f);
        cam.zNear = 0.08f;
        cam.zFar = 140.0f;
        const Vec3 dir{std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_),
                       std::cos(pitch_) * std::cos(yaw_)};
        cam.position = target_ + dir * distance_;
        // Never let the camera dip under the snow.
        cam.position.y = maxf(cam.position.y, 0.12f);
        cam.view = lookAt(cam.position, target_, Vec3{0, 1, 0});
        cam.proj = perspective(cam.fovY, cam.aspect, cam.zNear, cam.zFar);
        return cam;
    }

    void nudgeYaw(float d) { yaw_ += d; }

private:
    Vec3 target_{0, 2, 0};
    float yaw_ = 0.65f;
    float pitch_ = 0.17f;
    float distance_ = 8.0f;
    float targetDistance_ = 8.0f;
    float minDistance_ = 2.0f;
    float maxDistance_ = 30.0f;
    float idleTime_ = 0.0f;
    float height_ = 4.5f;
};

}  // namespace

int main(int argc, char** argv) {
    Options opts;
    if (!parseOptions(argc, argv, opts)) return 0;
    if (!opts.seedGiven) opts.seed = randomSeed();

    setupShaderPaths();

    Window window;
    if (!window.create("Christmas3D", opts.width, opts.height)) return 1;
    window.setVSync(opts.vsync && opts.screenshotPath.empty());
    gl::enableDebugOutput();

    Renderer renderer;
    if (!renderer.init(window.width(), window.height(), opts.msaa)) {
        std::fprintf(stderr, "Renderer initialisation failed. See the messages above.\n");
        return 1;
    }

    std::uint64_t seed = opts.seed;
    TreeScene scene = generateScene(seed, opts.theme, opts.opulent);
    renderer.setScene(scene);

    OrbitCamera camera;
    camera.frameScene(scene.height);

    RenderOptions ropts = opts.render;

    std::printf("\nSeed  %llu\nTheme %s\nTree  %.2f m tall, %zu triangles, %zu lights\nMSAA  %dx\n",
                static_cast<unsigned long long>(seed), scene.themeName.c_str(), scene.height,
                scene.triangleCount(), scene.lights.size(), renderer.msaaSamples());
    printControls();

    // ------------------------------------------------------------- the show --
    AudioPlayer audio;
    Show show;
    TextRenderer text;
    bool showMode = !opts.freeLook;

    if (showMode) {
        std::string lyrics;
        if (!res::loadText(IDR_LYRICS, lyrics)) {
            std::fprintf(stderr, "[show] no lyrics embedded; falling back to free-look\n");
            showMode = false;
        }

        // Always decode, even for a silent run: the song is what defines the
        // length of the show and the envelopes that drive the visuals, so
        // --no-music must not change the timeline, only the sound.
        double songLength = 150.0;
        if (showMode) {
            const void* mp3 = nullptr;
            std::size_t mp3Bytes = 0;
            std::string err;
            if (res::load(IDR_MUSIC, mp3, mp3Bytes) && audio.decode(mp3, mp3Bytes, err)) {
                songLength = audio.duration();
                if (opts.music && !audio.start(opts.startAt)) {
                    std::fprintf(stderr, "[show] no audio device; running on the wall clock\n");
                }
            } else {
                std::fprintf(stderr, "[show] music unavailable (%s); running silently\n",
                             err.empty() ? "no resource" : err.c_str());
            }
        }

        if (showMode) {
            show.setNativity(opts.nativity);
            show.build(lyrics, songLength, scene.height);

            const std::string lrc = findLrc(opts.lrcPath);
            // A fresh tap session ignores any existing timings; one resumed
            // part-way through needs them, or the lines already tapped would
            // be thrown away.
            const bool resuming = opts.tapSync && opts.startAt > 0.0;
            if (!lrc.empty() && (!opts.tapSync || resuming)) {
                std::ifstream f(lrc, std::ios::binary);
                std::ostringstream ss;
                ss << f.rdbuf();
                if (show.applyLrc(ss.str())) {
                    std::printf("Lyrics timed from %s\n", lrc.c_str());
                }
            }
            if (opts.tapSync) {
                std::printf("\n[sync] %zu lines to tap.\n"
                            "[sync] The line to tap is shown in the window.\n"
                            "       SPACE  the shown line starts now\n"
                            "       BACKSPACE  take back the last tap\n"
                            "       Esc    stop and write what you have tapped so far\n\n",
                            show.sungCount());
            } else {
                std::printf("Lyric timings are only estimated (first line at %.1f s);\n"
                            "use --sync to tap in the real ones, or --offset to nudge these.\n",
                            show.lineCount() ? show.line(0).start : 0.0);
            }
            show.shiftTimings(opts.lyricOffset);

            if (!text.init()) {
                std::fprintf(stderr, "[show] text shader failed; lyrics disabled\n");
            } else {
                const int fontId = res::fontByName(opts.fontName.c_str());
                const void* fontData = nullptr;
                std::size_t fontBytes = 0;
                std::string err;
                if (fontId && res::load(fontId, fontData, fontBytes) &&
                    text.loadFont(fontData, fontBytes, err)) {
                    std::printf("Lyric font: %s (\"%s\")\n", res::fontDisplayName(fontId),
                                text.fontFamily().c_str());
                } else {
                    std::fprintf(stderr, "[show] font '%s' unavailable: %s\n",
                                 opts.fontName.c_str(), err.empty() ? "unknown name" : err.c_str());
                }
            }
            printShowControls();
        }
    }

    std::size_t syncIndex = 0;
    if (opts.tapSync) {
        // Everything already timed before the resume point stays as it is.
        while (syncIndex < show.sungCount() && show.line(syncIndex).start < opts.startAt) {
            ++syncIndex;
        }
        if (syncIndex > 0) {
            std::printf("[sync] Resuming at line %zu of %zu.\n", syncIndex + 1,
                        show.sungCount());
        }
    }
    // Where this session started, so a resumed one that taps nothing does not
    // claim to have timed the lines it merely loaded.
    const std::size_t syncFirst = syncIndex;
    double showTime = opts.startAt;

    // Rasterise every line up front: it avoids a hitch the first time a line
    // appears, and lets all the lyrics share one size, which looks far steadier
    // than each line sizing itself. What matters is the widest line, measured
    // as quad-width per unit of cap height.
    float widestLyric = 1.0f;
    float widestFinale = 1.0f;
    if (showMode && text.ready()) {
        for (std::size_t i = 0; i < show.lineCount(); ++i) {
            const ShowLine& l = show.line(i);
            const TextRenderer::Line* glyphs = text.line(l.text);
            if (!glyphs || glyphs->width <= 0) continue;
            const float body = static_cast<float>(glyphs->height - glyphs->pad * 2);
            if (body < 1.0f) continue;
            const float ratio = static_cast<float>(glyphs->width) / body;
            if (l.finale) widestFinale = maxf(widestFinale, ratio);
            else widestLyric = maxf(widestLyric, ratio);
        }
    }

    LARGE_INTEGER freq, prev, startTime;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&prev);
    startTime = prev;

    float sceneTime = 0.0f;
    bool paused = false;
    bool autoSpin = true;
    int frameCount = 0;
    float fpsAccum = 0.0f;
    int fpsFrames = 0;
    float displayFps = 0.0f;

    const bool screenshotMode = !opts.screenshotPath.empty();
    const bool recordMode = !opts.recordPath.empty();

    // Writing the film out frame by frame rather than capturing the screen:
    // the result does not depend on what the machine can draw in real time,
    // and nothing drawn over the window -- a capture tool's own overlay, for
    // one -- can get into it.
    Recorder recorder;
    std::vector<unsigned char> frameBytes;
    // Where the soundtrack is up to, in sample frames. A recording that
    // starts part-way through the show has to start the song there too, or
    // the words come out against the wrong music.
    std::size_t audioCursor = 0;
    const std::size_t audioStart =
        audio.decoded()
            ? static_cast<std::size_t>(std::max(0.0, opts.startAt) * audio.sampleRate())
            : 0;
    long long recordedFrames = 0;
    double tRead = 0.0, tEncode = 0.0;   // seconds per stage, for --record
    const double recordEnd = showMode ? show.endTime() : 30.0;
    if (recordMode) {
        // Enough bits for a scene that is mostly gradient and falling snow,
        // both of which punish a low bitrate.
        const int kbps = opts.recordKbps > 0
                             ? opts.recordKbps
                             : std::max(2000, window.width() * window.height() / 180);
        std::string err;
        if (!recorder.begin(opts.recordPath, window.width(), window.height(), opts.recordFps,
                            kbps, audio.decoded() ? audio.sampleRate() : 0,
                            audio.decoded() ? audio.channels() : 0, err)) {
            std::fprintf(stderr, "[record] %s\n", err.c_str());
            return 1;
        }
        std::printf("\nRecording %d x %d at %d fps, %d kbps, %.0f seconds -> %s\n",
                    window.width() & ~1, window.height() & ~1, opts.recordFps, kbps, recordEnd,
                    opts.recordPath.c_str());
    }

    while (window.pump()) {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        float dt = static_cast<float>(static_cast<double>(now.QuadPart - prev.QuadPart) /
                                      static_cast<double>(freq.QuadPart));
        prev = now;
        dt = clampf(dt, 0.0001f, 0.1f);
        // Offscreen capture runs on a fixed clock so the result is repeatable.
        if (screenshotMode) dt = 1.0f / 60.0f;
        if (recordMode) dt = 1.0f / static_cast<float>(opts.recordFps);

        if (window.consumeResize()) renderer.resize(window.width(), window.height());

        const Input& in = window.input();

        if (in.pressed[VK_ESCAPE]) window.requestClose();
        // SPACE is the tap key while authoring timings, so it must not
        // also stop the clock it is measuring against.
        if (in.pressed[VK_SPACE] && !opts.tapSync) paused = !paused;
        if (in.pressed['R']) {
            seed = randomSeed();
            scene = generateScene(seed, opts.theme, opts.opulent);
            renderer.setScene(scene);
            camera.frameScene(scene.height);
            std::printf("Seed %llu -- %s (%zu triangles, %zu lights)\n",
                        static_cast<unsigned long long>(seed), scene.themeName.c_str(),
                        scene.triangleCount(), scene.lights.size());
        }
        if (in.pressed['G']) {
            scene = generateScene(seed, opts.theme, opts.opulent);
            renderer.setScene(scene);
        }
        if (in.pressed['B']) ropts.bloom = !ropts.bloom;
        if (in.pressed['N']) ropts.snow = !ropts.snow;
        if (in.pressed['H']) ropts.shadows = !ropts.shadows;
        if (in.pressed['C']) {
            ropts.clusteredLighting = !ropts.clusteredLighting;
            std::printf("Clustered lighting %s\n", ropts.clusteredLighting ? "ON" : "OFF (brute force)");
        }
        if (in.pressed['T']) ropts.twinkle = !ropts.twinkle;
        if (in.pressed['L']) ropts.lightsOn = !ropts.lightsOn;
        if (in.pressed['A']) autoSpin = !autoSpin;
        if (in.pressed[VK_OEM_4]) ropts.exposure = maxf(0.05f, ropts.exposure * 0.85f);
        if (in.pressed[VK_OEM_6]) ropts.exposure = minf(8.0f, ropts.exposure * 1.18f);
        if (in.pressed[VK_F1]) printControls();
        if (in.pressed[VK_F5]) {
            std::printf("%s\n", renderer.reloadShaders()
                                    ? "Shaders reloaded."
                                    : "Shader reload failed; kept the old ones.");
        }

        if (showMode && in.pressed['F']) {
            opts.freeLook = !opts.freeLook;
            camera.frameScene(scene.height);
        }

        // ---- follow the music (for timing only: the picture never jumps) --
        if (showMode) {
            if (!paused) {
                showTime += dt;
                // Once the buffer has played out the device's position
                // stops advancing, and following it would freeze the show on
                // the last moment of the song instead of letting the card come.
                if (audio.playing() && audio.position() < audio.duration() - 0.10) {
                    // Lock to the audio device, but ease onto it so a coarse
                    // position report cannot make the camera stutter.
                    const double real = audio.position();
                    const double drift = real - showTime;
                    if (std::fabs(drift) > 0.15) showTime = real;
                    else showTime += drift * 0.05;
                }
            }
            if (opts.tapSync && in.pressed[VK_SPACE] && syncIndex < show.sungCount()) {
                show.setLineStart(syncIndex, showTime);
                std::printf("[sync] %6.2f  %s\n", showTime, show.line(syncIndex).text.c_str());
                ++syncIndex;
            }
            // Mistime one and you would otherwise have to start the song over.
            if (opts.tapSync && in.pressed[VK_BACK] && syncIndex > 0) {
                --syncIndex;
                std::printf("[sync] took back  %s\n", show.line(syncIndex).text.c_str());
            }
        }

        camera.update(in, dt, autoSpin);
        if (!paused) sceneTime += dt;

        const float aspect =
            static_cast<float>(window.width()) / static_cast<float>(std::max(1, window.height()));
        if (showMode) {
            show.backdrop(showTime, ropts.backdropFrom, ropts.backdropTo, ropts.backdropMix);
            // The tree and the forest sink out of focus for the closing card.
            ropts.defocus = show.finale(showTime);
        }
        const Camera cam = (showMode && !opts.freeLook)
                               ? show.camera(showTime, aspect)
                               : camera.toCamera(window.width(), window.height());
        renderer.render(cam, sceneTime, paused ? 0.0f : dt, ropts);

        // ---- lyrics, drawn into the final image -------------------------
        renderer.beginOverlay();
        if (showMode && text.ready()) {
            Show::Visible visible[Show::kMaxVisible];
            // The scrolling column is replaced by the tap prompt below while
            // timings are being authored.
            const int count =
                opts.tapSync ? 0 : show.visibleLines(showTime, visible, Show::kMaxVisible);

            // One size for the whole column, set by its widest line, so the
            // block reads as a single piece of writing. The height is capped
            // so even the longest line stays inside the band on the right.
            const float band = 0.50f;   // fraction of the screen width
            const float lyricHeight = minf(0.065f, band * aspect / widestLyric);
            const float rightEdge = 0.955f;
            const float baseY = 0.215f;
            const float spacing = lyricHeight * 2.25f;

            // While tapping timings in, the column is replaced by the line
            // waiting to be tapped (bright, in place) with the next two above
            // it, so the whole job can be done watching the window.
            for (int k = opts.tapSync ? 2 : -1; k >= 0; --k) {
                const std::size_t idx = syncIndex + static_cast<std::size_t>(k);
                if (idx >= show.sungCount()) continue;
                const TextRenderer::Line* glyphs = text.line(show.line(idx).text);
                if (!glyphs) continue;
                text.drawScreen(*glyphs, window.width(), window.height(), rightEdge,
                                baseY + static_cast<float>(k) * spacing, lyricHeight,
                                (k == 0) ? 1.0f : 0.30f, 0.0f, 0.0f, showTime);
            }

            // Oldest first, so a fresh line draws over the snow shed by the
            // one above it.
            for (int k = count - 1; k >= 0; --k) {
                const Show::Visible& v = visible[k];
                const ShowLine& lyric = show.line(v.index);
                const TextRenderer::Line* glyphs = text.line(lyric.text);
                if (!glyphs) continue;

                // Rises as the column scrolls, and fades out towards the top.
                const float y = baseY + v.slot * spacing;
                // Snow keeps gathering as a line rises; the line itself
                // fades away gradually over the upper half of the frame.
                const float snow = minf(1.0f, v.cover * 2.1f);
                const float fade = 1.0f - smoothstepf(0.40f, 0.95f, v.cover);
                // Room below for shed snow to keep falling past the next line.
                // A line that has nearly faded sheds nothing anyone can see,
                // so it does not pay for the tall quad.
                const float tail = spacing * 1.5f * smoothstepf(0.0f, 0.45f, fade);
                text.drawScreen(*glyphs, window.width(), window.height(), rightEdge, y,
                                lyricHeight, v.opacity * fade, snow, tail, showTime);
            }

            // ---- the closing card, once the lyrics have gone -------------
            const float fin = show.finale(showTime);
            if (fin > 0.002f && show.lineCount() > show.sungCount()) {
                const ShowLine& card = show.line(show.lineCount() - 1);
                const TextRenderer::Line* glyphs = text.line(card.text);
                if (glyphs) {
                    // Larger than the lyrics, and halfway up: the frame is its
                    // own by now, with only the blurred tree to share it with.
                    const float cardHeight = minf(0.105f, 0.62f * aspect / widestFinale);
                    text.drawScreen(*glyphs, window.width(), window.height(), rightEdge, 0.5f,
                                    cardHeight, fin, show.finaleSnow(showTime),
                                    cardHeight * 2.0f, showTime);
                }
            }
        }
        if (recordMode) {
            std::string err;
            LARGE_INTEGER a, b, c;
            QueryPerformanceCounter(&a);
            renderer.readFrameBGRA(frameBytes);
            QueryPerformanceCounter(&b);
            const bool videoOk = recorder.writeVideo(frameBytes.data(), err);
            QueryPerformanceCounter(&c);
            tRead += static_cast<double>(b.QuadPart - a.QuadPart) / freq.QuadPart;
            tEncode += static_cast<double>(c.QuadPart - b.QuadPart) / freq.QuadPart;
            if (!videoOk) {
                std::fprintf(stderr, "\n[record] %s\n", err.c_str());
                break;
            }
            // The slice of song belonging to this frame, so the sound stays
            // locked to the picture however long the frame took to draw.
            if (audio.decoded()) {
                if (recordedFrames == 0) audioCursor = audioStart;
                ++recordedFrames;
                const std::size_t upTo =
                    audioStart + static_cast<std::size_t>(recordedFrames *
                                                          static_cast<long long>(audio.sampleRate()) /
                                                          opts.recordFps);
                const std::size_t have = audio.frameCount();
                const std::size_t end = std::min(upTo, have);
                if (end > audioCursor) {
                    const std::size_t n = end - audioCursor;
                    if (!recorder.writeAudio(
                            audio.samples() + audioCursor * audio.channels(), n, err)) {
                        std::fprintf(stderr, "\n[record] %s\n", err.c_str());
                        break;
                    }
                    audioCursor = end;
                }
            }
            if ((recordedFrames % 60) == 0) {
                std::printf("\r  %5.1f / %.0f s  (%.0f%%)", showTime, recordEnd,
                            100.0 * showTime / recordEnd);
                std::fflush(stdout);
            }
            if (showTime >= recordEnd) {
                std::printf("\r  %5.1f / %.0f s  (100%%)\n", recordEnd, recordEnd);
                break;
            }
        }

        renderer.present();

        bool wantShot = in.pressed[VK_F2];
        window.endFrame();
        ++frameCount;

        if (screenshotMode && frameCount >= std::max(1, opts.screenshotFrames)) {
            LARGE_INTEGER end;
            QueryPerformanceCounter(&end);
            const double seconds = static_cast<double>(end.QuadPart - startTime.QuadPart) /
                                   static_cast<double>(freq.QuadPart);
            std::printf("Rendered %d frames in %.2f s (%.1f fps, %d draw calls/frame)\n",
                        frameCount, seconds, frameCount / seconds, renderer.stats().drawCalls);
            if (renderer.saveScreenshot(opts.screenshotPath)) {
                std::printf("Wrote %s (%dx%d, seed %llu)\n", opts.screenshotPath.c_str(),
                            window.width(), window.height(),
                            static_cast<unsigned long long>(seed));
            }
            break;
        }
        if (wantShot) {
            if (renderer.saveScreenshot("screenshot.png")) std::printf("Wrote screenshot.png\n");
        }

        window.present();

        fpsAccum += dt;
        ++fpsFrames;
        if (fpsAccum > 0.4f) {
            displayFps = static_cast<float>(fpsFrames) / fpsAccum;
            fpsAccum = 0.0f;
            fpsFrames = 0;
            char title[256];
            if (showMode && !opts.freeLook) {
                std::snprintf(title, sizeof(title),
                              "Christmas3D  |  %s  |  %02d:%05.2f / %02d:%05.2f  |  %.0f fps",
                              scene.themeName.c_str(), static_cast<int>(showTime / 60.0),
                              showTime - 60.0 * static_cast<int>(showTime / 60.0),
                              static_cast<int>(show.duration() / 60.0),
                              show.duration() - 60.0 * static_cast<int>(show.duration() / 60.0),
                              displayFps);
                window.setTitle(title);
                continue;
            }
            std::snprintf(title, sizeof(title),
                          "Christmas3D  |  seed %llu  |  %s  |  %.0f fps  |  %.0fk tris  |  %d lights%s",
                          static_cast<unsigned long long>(seed), scene.themeName.c_str(), displayFps,
                          static_cast<double>(renderer.stats().triangles) / 1000.0,
                          renderer.stats().lights,
                          ropts.clusteredLighting ? "  |  clustered" : "  |  brute force");
            window.setTitle(title);
        }
    }

    if (opts.tapSync && syncIndex > syncFirst) {
        // Next to the executable, which is the first place findLrc looks.
        const std::string path = exeDir() + "/lyrics.lrc";
        std::ofstream out(path, std::ios::binary);
        if (out) {
            out << show.toLrc();
            std::printf("\nWrote %s: %zu of %zu lines timed (%zu tapped just now).\n"
                        "It is picked up automatically next run; --at %.0f --sync resumes here.\n",
                        path.c_str(), syncIndex, show.sungCount(), syncIndex - syncFirst,
                        syncIndex ? show.line(syncIndex - 1).start : 0.0);
        }
    }

    if (recordMode) {
        std::string err;
        if (recorder.end(err)) {
            std::printf("Wrote %s -- %.1f seconds, H.264 + AAC in MP4.\n",
                        opts.recordPath.c_str(), recorder.seconds());
            if (recordedFrames > 0) {
                const double n = static_cast<double>(recordedFrames);
                std::printf("  per frame: read back %.0f ms, encode %.0f ms\n",
                            1000.0 * tRead / n, 1000.0 * tEncode / n);
            }
        } else {
            std::fprintf(stderr, "[record] %s\n", err.c_str());
        }
    }

    audio.stop();
    text.shutdown();
    renderer.shutdown();
    window.destroy();
    return 0;
}

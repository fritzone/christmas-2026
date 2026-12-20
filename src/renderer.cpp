#include "renderer.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "image_png.h"
#include "rng.h"

using namespace m3;

namespace {

// ---- the fixed night-time environment --------------------------------------
const Vec3 kMoonDir = normalize(Vec3{-0.42f, 0.50f, -0.76f});
const Vec3 kMoonColor{0.34f, 0.46f, 0.78f};
constexpr float kMoonIntensity = 1.05f;
const Vec3 kSkyAmbient{0.042f, 0.058f, 0.098f};
const Vec3 kGroundAmbient{0.026f, 0.030f, 0.038f};
const Vec3 kZenithColor{0.0045f, 0.011f, 0.032f};
const Vec3 kHorizonColor{0.030f, 0.048f, 0.082f};
// Must agree with what sky.frag mixes towards at the horizon, or the snow
// field and the sky meet at a visible seam.
const Vec3 kFogColor{0.057f, 0.088f, 0.149f};
constexpr float kFogDensity = 0.021f;

constexpr int kSnowCount = 48000;

// A real flame is never still: it wanders, leans into draughts, stretches when
// it flares and shortens when it gutters. Layered sines at incommensurate rates
// give that without any obvious period, and a slower product of two sines acts
// as the draught that occasionally makes it dance properly.
FlameState evaluateFlame(const FlameAnim& f, float time) {
    const float t = time * f.speed;
    const float p = f.phase;

    // A candle flickers at a few hertz, so the sway lives around 0.7-2.5 Hz
    // with finer jitter riding on top.
    const float sx = 0.55f * std::sin(t * 4.30f + p) +
                     0.30f * std::sin(t * 9.10f + p * 2.1f) +
                     0.15f * std::sin(t * 15.70f + p * 3.7f);
    const float sz = 0.55f * std::sin(t * 4.70f + p * 1.3f + 2.1f) +
                     0.30f * std::sin(t * 8.30f + p * 0.7f) +
                     0.15f * std::sin(t * 14.30f + p * 2.9f);

    // A draught that comes and goes every few seconds, when the flame really
    // leans over and dances rather than just trembling.
    const float draught = std::sin(t * 0.90f + p * 0.6f) * std::sin(t * 0.57f + p * 1.9f);
    const float gust = smoothstepf(0.10f, 0.75f, draught);
    const float energy = 0.6f * std::sin(t * 5.30f + p * 1.7f) +
                         0.4f * std::sin(t * 11.10f + p * 0.9f);

    FlameState s;
    // A lean of 1.0 throws the tip sideways by a full flame height.
    const float leanAmp = 0.40f + 0.75f * gust;
    s.leanX = sx * leanAmp;
    s.leanZ = sz * leanAmp;
    s.stretch = clampf(1.0f + 0.16f * energy + 0.22f * gust, 0.80f, 1.40f);
    s.wave = saturate(0.55f + 0.45f * energy + 0.20f * gust);
    return s;
}

struct GpuLight {
    float positionRadius[4];
    float colorIntensity[4];
};

struct GpuFlake {
    float positionSize[4];
    float velocityPhase[4];
};

void setTextureSampling(GLenum target, GLenum minFilter, GLenum magFilter, GLenum wrap) {
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, static_cast<GLint>(minFilter));
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, static_cast<GLint>(magFilter));
    glTexParameteri(target, GL_TEXTURE_WRAP_S, static_cast<GLint>(wrap));
    glTexParameteri(target, GL_TEXTURE_WRAP_T, static_cast<GLint>(wrap));
}

}  // namespace

Renderer::~Renderer() { shutdown(); }

// ------------------------------------------------------------------ setup ----
bool Renderer::init(int width, int height, int msaaSamples) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);

    GLint maxSamples = 4;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    msaaSamples_ = std::clamp(msaaSamples, 1, static_cast<int>(maxSamples));

    glGenVertexArrays(1, &emptyVao_);

    if (!createPrograms()) return false;
    createTargets();
    createShadowMap();
    createClusterBuffers();
    createSnowBuffers();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    return true;
}

bool Renderer::createPrograms() {
    bool ok = true;
    ok &= pbr_.loadGraphics("pbr.vert", "pbr.frag");
    ok &= depth_.loadGraphics("depth.vert", "depth.frag");
    ok &= sky_.loadGraphics("fullscreen.vert", "sky.frag");
    ok &= cluster_.loadCompute("cluster.comp");
    ok &= snowUpdate_.loadCompute("snow_update.comp");
    ok &= snowDraw_.loadGraphics("snow.vert", "snow.frag");
    ok &= bloomDown_.loadGraphics("fullscreen.vert", "bloom_down.frag");
    ok &= bloomUp_.loadGraphics("fullscreen.vert", "bloom_up.frag");
    ok &= composite_.loadGraphics("fullscreen.vert", "composite.frag");
    if (!ok) std::fprintf(stderr, "[renderer] one or more programs failed to build\n");
    return ok;
}

bool Renderer::reloadShaders() {
    bool ok = true;
    ok &= pbr_.reload();
    ok &= depth_.reload();
    ok &= sky_.reload();
    ok &= cluster_.reload();
    ok &= snowUpdate_.reload();
    ok &= snowDraw_.reload();
    ok &= bloomDown_.reload();
    ok &= bloomUp_.reload();
    ok &= composite_.reload();
    return ok;
}

void Renderer::createTargets() {
    destroyTargets();

    // --- multisampled HDR target ---
    glGenFramebuffers(1, &msaaFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, msaaFbo_);
    glGenRenderbuffers(1, &msaaColor_);
    glBindRenderbuffer(GL_RENDERBUFFER, msaaColor_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaaSamples_, GL_RGBA16F, width_, height_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msaaColor_);
    glGenRenderbuffers(1, &msaaDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, msaaDepth_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, msaaSamples_, GL_DEPTH_COMPONENT24, width_,
                                     height_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msaaDepth_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[renderer] MSAA framebuffer incomplete (samples=%d)\n", msaaSamples_);
    }

    // --- resolved HDR texture ---
    glGenTextures(1, &hdrTex_);
    glBindTexture(GL_TEXTURE_2D, hdrTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width_, height_, 0, GL_RGBA, GL_FLOAT, nullptr);
    setTextureSampling(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &resolveFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, resolveFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hdrTex_, 0);

    // --- final LDR image (also the screenshot source) ---
    glGenTextures(1, &ldrTex_);
    glBindTexture(GL_TEXTURE_2D, ldrTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width_, height_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    setTextureSampling(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &ldrFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ldrTex_, 0);

    // --- bloom mip chain, starting at half resolution ---
    for (int i = 0; i < kBloomMips; ++i) {
        bloomWidth_[i] = std::max(1, (width_ / 2) >> i);
        bloomHeight_[i] = std::max(1, (height_ / 2) >> i);
        glGenTextures(1, &bloomTex_[i]);
        glBindTexture(GL_TEXTURE_2D, bloomTex_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bloomWidth_[i], bloomHeight_[i], 0, GL_RGBA,
                     GL_FLOAT, nullptr);
        setTextureSampling(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &bloomFbo_[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTex_[i], 0);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::destroyTargets() {
    if (msaaColor_) { glDeleteRenderbuffers(1, &msaaColor_); msaaColor_ = 0; }
    if (msaaDepth_) { glDeleteRenderbuffers(1, &msaaDepth_); msaaDepth_ = 0; }
    if (msaaFbo_) { glDeleteFramebuffers(1, &msaaFbo_); msaaFbo_ = 0; }
    if (hdrTex_) { glDeleteTextures(1, &hdrTex_); hdrTex_ = 0; }
    if (resolveFbo_) { glDeleteFramebuffers(1, &resolveFbo_); resolveFbo_ = 0; }
    if (ldrTex_) { glDeleteTextures(1, &ldrTex_); ldrTex_ = 0; }
    if (ldrFbo_) { glDeleteFramebuffers(1, &ldrFbo_); ldrFbo_ = 0; }
    for (int i = 0; i < kBloomMips; ++i) {
        if (bloomTex_[i]) { glDeleteTextures(1, &bloomTex_[i]); bloomTex_[i] = 0; }
        if (bloomFbo_[i]) { glDeleteFramebuffers(1, &bloomFbo_[i]); bloomFbo_[i] = 0; }
    }
}

void Renderer::createShadowMap() {
    glGenTextures(1, &shadowTex_);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, shadowSize_, shadowSize_, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    setTextureSampling(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_BORDER);
    const GLfloat border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);

    glGenFramebuffers(1, &shadowFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex_, 0);
    glDrawBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[renderer] shadow framebuffer incomplete\n");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::createClusterBuffers() {
    glGenBuffers(1, &lightSsbo_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, lightSsbo_);
    glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(sizeof(GpuLight) * kMaxLights),
                 nullptr, GL_DYNAMIC_DRAW);

    glGenBuffers(1, &clusterCountSsbo_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, clusterCountSsbo_);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 static_cast<GLsizeiptr>(sizeof(GLuint) * kClusterCount), nullptr, GL_DYNAMIC_DRAW);

    glGenBuffers(1, &clusterIndexSsbo_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, clusterIndexSsbo_);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 static_cast<GLsizeiptr>(sizeof(GLuint) * kClusterCount * kMaxLightsPerCluster),
                 nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void Renderer::createSnowBuffers() {
    snowCount_ = kSnowCount;
    std::vector<GpuFlake> flakes(static_cast<std::size_t>(snowCount_));
    Rng rng(0xC0FFEEULL);
    for (GpuFlake& f : flakes) {
        f.positionSize[0] = rng.range(-20.0f, 20.0f);
        f.positionSize[1] = rng.range(-1.0f, 17.0f);
        f.positionSize[2] = rng.range(-20.0f, 20.0f);
        f.positionSize[3] = rng.range(0.016f, 0.045f);
        f.velocityPhase[0] = rng.sym(0.12f);
        f.velocityPhase[1] = -rng.range(0.35f, 1.15f);
        f.velocityPhase[2] = rng.sym(0.12f);
        f.velocityPhase[3] = rng.range(0.0f, kTwoPi);
    }
    glGenBuffers(1, &snowSsbo_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, snowSsbo_);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 static_cast<GLsizeiptr>(flakes.size() * sizeof(GpuFlake)), flakes.data(),
                 GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void Renderer::resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    createTargets();
}

void Renderer::shutdown() {
    items_.clear();
    destroyTargets();
    if (shadowTex_) { glDeleteTextures(1, &shadowTex_); shadowTex_ = 0; }
    if (shadowFbo_) { glDeleteFramebuffers(1, &shadowFbo_); shadowFbo_ = 0; }
    if (lightSsbo_) { glDeleteBuffers(1, &lightSsbo_); lightSsbo_ = 0; }
    if (clusterCountSsbo_) { glDeleteBuffers(1, &clusterCountSsbo_); clusterCountSsbo_ = 0; }
    if (clusterIndexSsbo_) { glDeleteBuffers(1, &clusterIndexSsbo_); clusterIndexSsbo_ = 0; }
    if (snowSsbo_) { glDeleteBuffers(1, &snowSsbo_); snowSsbo_ = 0; }
    if (emptyVao_) { glDeleteVertexArrays(1, &emptyVao_); emptyVao_ = 0; }
}

// ------------------------------------------------------------------ scene ----
void Renderer::addProp(const Prop& prop, int surface, bool castsShadow) {
    if (prop.data.indices.empty()) return;
    auto item = std::make_unique<DrawItem>();
    item->mesh.create(prop.data);
    item->mesh.setInstances({makeInstance(identity(), prop.material)});
    item->surface = surface;
    item->castsShadow = castsShadow;
    items_.push_back(std::move(item));
}

void Renderer::addInstanced(const InstancedProp& prop, int surface, bool castsShadow) {
    if (prop.proto.indices.empty() || prop.instances.empty()) return;
    auto item = std::make_unique<DrawItem>();
    item->mesh.create(prop.proto);
    item->mesh.setInstances(prop.instances);
    item->surface = surface;
    item->castsShadow = castsShadow;
    items_.push_back(std::move(item));
}

void Renderer::setScene(const TreeScene& scene) {
    items_.clear();
    lights_ = scene.lights;
    sceneTriangles_ = scene.triangleCount();
    sceneHeight_ = scene.height;
    sceneRadius_ = scene.radius;
    starLightIndex_ = scene.starLightIndex;
    flames_ = scene.flames;

    addProp(scene.ground, kSurfaceSnow, /*castsShadow=*/false);
    addProp(scene.bark, kSurfaceBark, true);
    addProp(scene.wire, kSurfaceDefault, false);
    addProp(scene.pot, kSurfaceDefault, true);
    addInstanced(scene.needles, kSurfaceNeedle, true);
    addInstanced(scene.candles, kSurfaceDefault, true);
    addInstanced(scene.strawStars, kSurfaceDefault, true);
    addInstanced(scene.gifts, kSurfaceDefault, true);
    addInstanced(scene.baubles, kSurfaceOrnament, true);

    // The emissive pieces are kept addressable so they can twinkle in step
    // with their point lights.
    bulbInstances_ = scene.bulbs.instances;
    if (!bulbInstances_.empty()) {
        addInstanced(scene.bulbs, kSurfaceDefault, false);
        bulbItemIndex_ = items_.size() - 1;
    } else {
        bulbItemIndex_ = kNoItem;
    }

    starInstance_ = makeInstance(identity(), scene.star.material);
    if (!scene.star.data.indices.empty()) {
        addProp(scene.star, kSurfaceDefault, false);
        starItemIndex_ = items_.size() - 1;
    } else {
        starItemIndex_ = kNoItem;
    }

    stats_.triangles = sceneTriangles_;
    stats_.lights = static_cast<int>(lights_.size());
}

// ----------------------------------------------------------------- frame -----
void Renderer::updateLightBuffer(float time, const RenderOptions& options) {
    // Animate the candle flames first: they drive both their own geometry and
    // the light that stands for them.
    flameStates_.clear();
    const bool animateFlames = options.twinkle && options.lightsOn;
    if (!flames_.empty()) {
        flameStates_.reserve(flames_.size());
        for (const FlameAnim& f : flames_) {
            flameStates_.push_back(animateFlames ? evaluateFlame(f, time) : FlameState{});
        }
    }

    std::vector<GpuLight> gpu;
    gpu.reserve(lights_.size());
    modulation_.resize(lights_.size());

    for (std::size_t i = 0; i < lights_.size(); ++i) {
        const PointLight& l = lights_[i];
        const bool isFlame = i < flameStates_.size();

        float mod = 1.0f;
        Vec3 position = l.position;
        Vec3 colour = l.color;

        if (isFlame) {
            // The flame animation is the flicker; no separate twinkle needed.
            const FlameState& s = flameStates_[i];
            const FlameAnim& f = flames_[i];
            mod = 1.0f - l.twinkleDepth * (1.0f - s.wave);
            // Keep the light inside the moving flame rather than at the wick.
            position.x += s.leanX * f.height * 0.45f;
            position.z += s.leanZ * f.height * 0.45f;
            position.y += f.height * (s.stretch - 1.0f) * 0.45f;
            // A guttering flame burns redder than a flaring one.
            const float heat = 0.55f + 0.45f * s.wave;
            colour.y *= 0.78f + 0.22f * heat;
            colour.z *= 0.55f + 0.45f * heat;
        } else if (options.twinkle) {
            // Two incommensurate sines: a single one reads as a mechanical pulse.
            const float slow = std::sin(time * l.twinkleSpeed * 1.9f + l.twinklePhase);
            const float fast = std::sin(time * l.twinkleSpeed * 4.7f + l.twinklePhase * 2.3f);
            const float wave = 0.5f + 0.5f * (0.72f * slow + 0.28f * fast);
            mod = 1.0f - l.twinkleDepth * (1.0f - wave);
        }
        if (!options.lightsOn) mod = 0.0f;
        modulation_[i] = mod;

        GpuLight g{};
        g.positionRadius[0] = position.x;
        g.positionRadius[1] = position.y;
        g.positionRadius[2] = position.z;
        g.positionRadius[3] = l.radius;
        g.colorIntensity[0] = colour.x;
        g.colorIntensity[1] = colour.y;
        g.colorIntensity[2] = colour.z;
        g.colorIntensity[3] = l.intensity * mod;
        gpu.push_back(g);
    }

    if (!gpu.empty()) {
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, lightSsbo_);
        glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0,
                        static_cast<GLsizeiptr>(gpu.size() * sizeof(GpuLight)), gpu.data());
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
    }

    // Make the visible bulbs and the star brighten and dim with their lights.
    if (bulbItemIndex_ != kNoItem && !bulbInstances_.empty()) {
        bulbScratch_ = bulbInstances_;
        const std::size_t n = std::min(bulbScratch_.size(), modulation_.size());
        for (std::size_t i = 0; i < n; ++i) {
            Instance& inst = bulbScratch_[i];
            const float m = modulation_[i];
            for (int c = 0; c < 3; ++c) inst.emissiveRoughness[c] *= m;

            if (i >= flameStates_.size()) continue;
            const FlameState& s = flameStates_[i];
            const FlameAnim& f = flames_[i];

            // Rebuild the flame transform: a lean that pivots about the wick,
            // plus a stretch that thins the flame as it grows (the wax burns at
            // roughly a constant rate, so a taller flame is a narrower one).
            const float hs = f.height * s.stretch;
            const float rw = f.radius / std::sqrt(maxf(s.stretch, 0.2f));
            inst.row0[0] = rw;   inst.row0[1] = s.leanX * hs; inst.row0[2] = 0.0f; inst.row0[3] = f.base.x;
            inst.row1[0] = 0.0f; inst.row1[1] = hs;           inst.row1[2] = 0.0f; inst.row1[3] = f.base.y;
            inst.row2[0] = 0.0f; inst.row2[1] = s.leanZ * hs; inst.row2[2] = rw;   inst.row2[3] = f.base.z;

            const float heat = 0.55f + 0.45f * s.wave;
            inst.emissiveRoughness[1] *= 0.78f + 0.22f * heat;
            inst.emissiveRoughness[2] *= 0.55f + 0.45f * heat;
        }
        items_[bulbItemIndex_]->mesh.updateInstances(bulbScratch_);
    }
    if (starItemIndex_ != kNoItem && starLightIndex_ < modulation_.size()) {
        Instance star = starInstance_;
        const float m = modulation_[starLightIndex_];
        for (int c = 0; c < 3; ++c) star.emissiveRoughness[c] *= m;
        items_[starItemIndex_]->mesh.updateInstances({star});
    }
}

void Renderer::buildClusters(const Camera& camera, const RenderOptions& options) {
    if (!options.clusteredLighting || lights_.empty() || !cluster_.valid()) return;
    cluster_.use();
    cluster_.set("uView", camera.view);
    cluster_.set("uLightCount", static_cast<int>(lights_.size()));
    cluster_.set("uZNear", camera.zNear);
    cluster_.set("uZFar", camera.zFar);
    cluster_.set("uTanHalfFovY", std::tan(camera.fovY * 0.5f));
    cluster_.set("uAspect", camera.aspect);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, lightSsbo_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, clusterCountSsbo_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, clusterIndexSsbo_);

    glDispatchCompute(static_cast<GLuint>(kClusterX / 4), static_cast<GLuint>(kClusterY / 4),
                      static_cast<GLuint>(kClusterZ / 4));
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}

Mat4 Renderer::computeShadowMatrix() const {
    const float radius = maxf(sceneRadius_ * 2.1f, sceneHeight_ * 0.78f);
    const Vec3 center{0.0f, sceneHeight_ * 0.42f, 0.0f};
    const Vec3 eye = center + kMoonDir * (radius * 2.2f);
    const Mat4 view = lookAt(eye, center, Vec3{0, 1, 0});
    const Mat4 proj = ortho(-radius, radius, -radius, radius, 0.05f, radius * 5.0f);
    return proj * view;
}

void Renderer::renderShadowMap(const Mat4& lightViewProj) {
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glViewport(0, 0, shadowSize_, shadowSize_);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.8f, 3.0f);

    depth_.use();
    depth_.set("uLightViewProj", lightViewProj);
    for (const auto& item : items_) {
        if (!item->castsShadow) continue;
        item->mesh.drawInstanced();
        ++stats_.drawCalls;
    }

    glDisable(GL_POLYGON_OFFSET_FILL);
}

void Renderer::renderSky(const Camera& camera, float time, const RenderOptions& options) {
    sky_.use();
    const Mat4 invViewProj = inverse(camera.proj * camera.view);
    sky_.set("uInvViewProj", invViewProj);
    sky_.set("uCameraPos", camera.position);
    sky_.set("uMoonDir", kMoonDir);
    sky_.set("uZenithColor", kZenithColor);
    sky_.set("uHorizonColor", kHorizonColor);
    sky_.set("uTime", time);
    sky_.set("uStarIntensity", 1.0f);
    sky_.set("uBackdropFrom", options.backdropFrom);
    sky_.set("uBackdropTo", options.backdropTo);
    sky_.set("uBackdropMix", options.backdropMix);

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    ++stats_.drawCalls;
}

void Renderer::renderGeometry(const Camera& camera, const Mat4& shadowMatrix, float time,
                              const RenderOptions& options) {
    pbr_.use();
    pbr_.set("uView", camera.view);
    pbr_.set("uProj", camera.proj);
    pbr_.set("uCameraPos", camera.position);
    pbr_.set("uMoonDir", kMoonDir);
    pbr_.set("uMoonColor", kMoonColor * kMoonIntensity);
    pbr_.set("uSkyColor", kSkyAmbient);
    pbr_.set("uGroundColor", kGroundAmbient);
    pbr_.set("uFogDensity", kFogDensity);
    pbr_.set("uFogColor", kFogColor);
    pbr_.set("uTime", time);
    pbr_.set("uShadowMatrix", shadowMatrix);
    pbr_.set("uShadowMap", 0);
    pbr_.set("uShadowTexel", 1.0f / static_cast<float>(shadowSize_));
    pbr_.set("uShadowEnabled", options.shadows ? 1 : 0);
    pbr_.set("uLightCount", static_cast<int>(lights_.size()));
    pbr_.set("uUseClusters", options.clusteredLighting ? 1 : 0);
    pbr_.set("uScreenSize", static_cast<float>(width_), static_cast<float>(height_));
    pbr_.set("uClusterZNear", camera.zNear);
    pbr_.set("uClusterZFar", camera.zFar);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, lightSsbo_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, clusterCountSsbo_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, clusterIndexSsbo_);

    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_CULL_FACE);

    for (const auto& item : items_) {
        pbr_.set("uSurface", item->surface);
        item->mesh.drawInstanced();
        ++stats_.drawCalls;
    }
}

void Renderer::renderSnow(const Camera& camera, float time, float deltaTime,
                          const RenderOptions& options) {
    if (!options.snow || snowCount_ <= 0) return;

    const int drawCount =
        std::max(0, static_cast<int>(static_cast<float>(snowCount_) * saturate(options.snowAmount)));
    if (drawCount == 0) return;

    // Keep the flurry box centred on what the camera is looking at.
    const Vec3 boxCenter{camera.position.x, sceneHeight_ * 0.55f, camera.position.z};
    const Vec3 boxExtent{18.0f, 11.0f, 18.0f};

    snowUpdate_.use();
    snowUpdate_.set("uDeltaTime", minf(deltaTime, 0.05f));
    snowUpdate_.set("uTime", time);
    snowUpdate_.set("uBoxCenter", boxCenter);
    snowUpdate_.set("uBoxExtent", boxExtent);
    snowUpdate_.set("uCount", drawCount);
    snowUpdate_.set("uWindStrength", 0.22f + 0.1f * std::sin(time * 0.17f));
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, snowSsbo_);
    glDispatchCompute(static_cast<GLuint>((drawCount + 255) / 256), 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    // Billboard basis straight out of the view matrix rows.
    const Vec3 camRight{camera.view.at(0, 0), camera.view.at(1, 0), camera.view.at(2, 0)};
    const Vec3 camUp{camera.view.at(0, 1), camera.view.at(1, 1), camera.view.at(2, 1)};

    snowDraw_.use();
    snowDraw_.set("uView", camera.view);
    snowDraw_.set("uProj", camera.proj);
    snowDraw_.set("uCamRight", camRight);
    snowDraw_.set("uCamUp", camUp);
    snowDraw_.set("uCameraPos", camera.position);
    snowDraw_.set("uSkyColor", kSkyAmbient);
    snowDraw_.set("uMoonDir", kMoonDir);
    snowDraw_.set("uMoonColor", kMoonColor * kMoonIntensity);
    snowDraw_.set("uLightCount", static_cast<int>(lights_.size()));
    snowDraw_.set("uUseClusters", options.clusteredLighting ? 1 : 0);
    snowDraw_.set("uScreenSize", static_cast<float>(width_), static_cast<float>(height_));
    snowDraw_.set("uClusterZNear", camera.zNear);
    snowDraw_.set("uClusterZFar", camera.zFar);

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, lightSsbo_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, clusterCountSsbo_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, clusterIndexSsbo_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, snowSsbo_);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(emptyVao_);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, drawCount);
    glEnable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    ++stats_.drawCalls;
}

void Renderer::runBloom(const RenderOptions& options) {
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);
    glBindVertexArray(emptyVao_);

    if (!options.bloom) {
        // Clear the chain so a stale glow does not linger when it is toggled.
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[0]);
        glViewport(0, 0, bloomWidth_[0], bloomHeight_[0]);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }

    // Downsample: full-res HDR -> mip0 -> ... -> mipN
    bloomDown_.use();
    bloomDown_.set("uSource", 0);
    bloomDown_.set("uThreshold", 1.35f);
    bloomDown_.set("uSoftKnee", 0.6f);
    glActiveTexture(GL_TEXTURE0);

    for (int i = 0; i < kBloomMips; ++i) {
        const int srcW = (i == 0) ? width_ : bloomWidth_[i - 1];
        const int srcH = (i == 0) ? height_ : bloomHeight_[i - 1];
        glBindTexture(GL_TEXTURE_2D, (i == 0) ? hdrTex_ : bloomTex_[i - 1]);
        bloomDown_.set("uTexelSize", 1.0f / static_cast<float>(srcW),
                       1.0f / static_cast<float>(srcH));
        bloomDown_.set("uPrefilter", i == 0 ? 1 : 0);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[i]);
        glViewport(0, 0, bloomWidth_[i], bloomHeight_[i]);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++stats_.drawCalls;
    }

    // Upsample with additive blending back down the chain.
    bloomUp_.use();
    bloomUp_.set("uSource", 0);
    bloomUp_.set("uRadius", 1.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBlendEquation(GL_FUNC_ADD);
    for (int i = kBloomMips - 2; i >= 0; --i) {
        glBindTexture(GL_TEXTURE_2D, bloomTex_[i + 1]);
        bloomUp_.set("uTexelSize", 1.0f / static_cast<float>(bloomWidth_[i + 1]),
                     1.0f / static_cast<float>(bloomHeight_[i + 1]));
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[i]);
        glViewport(0, 0, bloomWidth_[i], bloomHeight_[i]);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++stats_.drawCalls;
    }
    glDisable(GL_BLEND);
}

void Renderer::composite(float time, const RenderOptions& options) {
    glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo_);
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);

    composite_.use();
    composite_.set("uHdr", 0);
    composite_.set("uBloom", 1);
    composite_.set("uExposure", options.exposure);
    composite_.set("uBloomStrength", options.bloom ? options.bloomStrength : 0.0f);
    composite_.set("uVignette", 0.30f);
    composite_.set("uGrain", 0.018f);
    composite_.set("uDefocus", m3::clampf(options.defocus, 0.0f, 1.0f));
    composite_.set("uTime", time);
    composite_.set("uScreenSize", static_cast<float>(width_), static_cast<float>(height_));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTex_);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);

    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++stats_.drawCalls;

    glActiveTexture(GL_TEXTURE0);
}

void Renderer::render(const Camera& camera, float time, float deltaTime,
                      const RenderOptions& options) {
    stats_.drawCalls = 0;
    stats_.lights = static_cast<int>(lights_.size());
    stats_.triangles = sceneTriangles_;

    updateLightBuffer(time, options);

    const Mat4 shadowMatrix = computeShadowMatrix();
    if (options.shadows) renderShadowMap(shadowMatrix);

    buildClusters(camera, options);

    glBindFramebuffer(GL_FRAMEBUFFER, msaaFbo_);
    glViewport(0, 0, width_, height_);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    renderSky(camera, time, options);
    renderGeometry(camera, shadowMatrix, time, options);
    renderSnow(camera, time, deltaTime, options);

    // Resolve MSAA into the sampleable HDR texture.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, msaaFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo_);
    glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    runBloom(options);
    composite(time, options);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

void Renderer::beginOverlay() {
    glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo_);
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void Renderer::present() {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, ldrFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

bool Renderer::readFrameBGRA(std::vector<unsigned char>& out) {
    out.resize(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, ldrFbo_);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width_, height_, GL_BGRA, GL_UNSIGNED_BYTE, out.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    return true;
}

bool Renderer::saveScreenshot(const std::string& path) {
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width_) *
                                      static_cast<std::size_t>(height_) * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, ldrFbo_);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    // OpenGL hands back bottom-up rows; PNG wants top-down.
    return png::write(path, width_, height_, pixels.data(), /*flipVertically=*/true);
}

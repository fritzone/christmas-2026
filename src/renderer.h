// Deferred-free "forward+" renderer: clustered point lights built by a compute
// shader, PBR surface shading, a PCF shadow map for the moonlight, GPU-driven
// snow, an MSAA HDR target, a bloom mip chain and ACES tone mapping.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "gl46.h"
#include "math3d.h"
#include "mesh.h"
#include "shader.h"
#include "tree.h"

// Clustered shading grid. MUST match the CLUSTER_* defines in common.glsl.
constexpr int kClusterX = 16;
constexpr int kClusterY = 8;
constexpr int kClusterZ = 24;
constexpr int kMaxLightsPerCluster = 256;
constexpr int kClusterCount = kClusterX * kClusterY * kClusterZ;

struct Camera {
    m3::Mat4 view;
    m3::Mat4 proj;
    m3::Vec3 position{0, 0, 0};
    float fovY = m3::radians(50.0f);
    float aspect = 16.0f / 9.0f;
    float zNear = 0.08f;
    float zFar = 120.0f;
};

struct RenderOptions {
    bool bloom = true;
    bool clusteredLighting = true;
    bool snow = true;
    bool shadows = true;
    bool twinkle = true;
    bool lightsOn = true;
    float exposure = 1.35f;
    float bloomStrength = 0.16f;
    float snowAmount = 1.0f;  // 0..1 fraction of the particle budget drawn
    // 0..1. Throws the whole scene out of focus and dims it, for the closing
    // card at the end of the show.
    float defocus = 0.0f;

    // Which backdrop the sky shows, and the crossfade between two of them.
    int backdropFrom = 0;
    int backdropTo = 0;
    float backdropMix = 0.0f;
};

// The state of one candle flame at a moment in time, produced per frame from
// its FlameAnim and fed to both the flame mesh and its point light.
struct FlameState {
    float leanX = 0.0f;   // tangent of the lean, per unit of flame height
    float leanZ = 0.0f;
    float stretch = 1.0f;
    float wave = 1.0f;    // 0 = guttering, 1 = flaring; drives brightness
};

struct FrameStats {
    std::size_t triangles = 0;
    int lights = 0;
    int drawCalls = 0;
};

class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(int width, int height, int msaaSamples);
    void shutdown();

    // Uploads a generated scene; safe to call again to swap in a new seed.
    void setScene(const TreeScene& scene);
    void resize(int width, int height);
    bool reloadShaders();

    void render(const Camera& camera, float time, float deltaTime, const RenderOptions& options);

    // Overlays (lyrics) are drawn into the final LDR image between these two,
    // so they land in screenshots as well as on screen.
    void beginOverlay();
    void present();

    // Reads back the final LDR image and writes a PNG.
    bool saveScreenshot(const std::string& path);

    // The finished frame as 8-bit BGRA, bottom row first, which is both what
    // GL hands back and what the recorder's encoder wants. Resizes `out`.
    bool readFrameBGRA(std::vector<unsigned char>& out);

    const FrameStats& stats() const { return stats_; }
    int msaaSamples() const { return msaaSamples_; }

private:
    // Must match the SURFACE_* defines in pbr.frag.
    enum Surface { kSurfaceDefault = 0, kSurfaceSnow, kSurfaceBark, kSurfaceNeedle,
                   kSurfaceOrnament };

    struct DrawItem {
        Mesh mesh;
        int surface = kSurfaceDefault;  // selects the procedural detail to apply
        bool castsShadow = true;
    };

    bool createPrograms();
    void createTargets();
    void destroyTargets();
    void createShadowMap();
    void createClusterBuffers();
    void createSnowBuffers();

    void addProp(const Prop& prop, int surface, bool castsShadow);
    void addInstanced(const InstancedProp& prop, int surface, bool castsShadow);

    void updateLightBuffer(float time, const RenderOptions& options);
    void buildClusters(const Camera& camera, const RenderOptions& options);
    m3::Mat4 computeShadowMatrix() const;
    void renderShadowMap(const m3::Mat4& lightViewProj);
    void renderSky(const Camera& camera, float time, const RenderOptions& options);
    void renderGeometry(const Camera& camera, const m3::Mat4& shadowMatrix, float time,
                        const RenderOptions& options);
    void renderSnow(const Camera& camera, float time, float deltaTime, const RenderOptions& options);
    void runBloom(const RenderOptions& options);
    void composite(float time, const RenderOptions& options);

    int width_ = 0, height_ = 0;
    int msaaSamples_ = 4;

    static constexpr std::size_t kNoItem = static_cast<std::size_t>(-1);

    std::vector<std::unique_ptr<DrawItem>> items_;
    std::vector<PointLight> lights_;

    // The emissive bulbs and the star are re-uploaded each frame so they
    // flicker in step with the point lights they stand for.
    std::vector<Instance> bulbInstances_, bulbScratch_;
    std::vector<FlameAnim> flames_;
    std::vector<FlameState> flameStates_;
    std::vector<float> modulation_;
    Instance starInstance_;
    std::size_t bulbItemIndex_ = kNoItem;
    std::size_t starItemIndex_ = kNoItem;
    std::size_t starLightIndex_ = TreeScene::kNoLight;

    std::size_t sceneTriangles_ = 0;
    float sceneHeight_ = 4.5f;
    float sceneRadius_ = 1.5f;

    // Programs.
    Shader pbr_, depth_, sky_, cluster_, snowUpdate_, snowDraw_, bloomDown_, bloomUp_, composite_;

    // Render targets.
    GLuint msaaFbo_ = 0, msaaColor_ = 0, msaaDepth_ = 0;
    GLuint resolveFbo_ = 0, hdrTex_ = 0;
    GLuint ldrFbo_ = 0, ldrTex_ = 0;

    static constexpr int kBloomMips = 6;
    GLuint bloomFbo_[kBloomMips] = {};
    GLuint bloomTex_[kBloomMips] = {};
    int bloomWidth_[kBloomMips] = {};
    int bloomHeight_[kBloomMips] = {};

    GLuint shadowFbo_ = 0, shadowTex_ = 0;
    int shadowSize_ = 2048;

    GLuint lightSsbo_ = 0;
    GLuint clusterCountSsbo_ = 0;
    GLuint clusterIndexSsbo_ = 0;

    GLuint snowSsbo_ = 0;
    int snowCount_ = 0;

    GLuint emptyVao_ = 0;

    FrameStats stats_;
};

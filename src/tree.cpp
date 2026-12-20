#include "tree.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "rng.h"

using namespace m3;

namespace {

// --------------------------------------------------------------- helpers -----
// Colours are authored the way a human reads them (sRGB 0..1) and converted to
// the linear space the shading maths needs.
Vec3 srgb(float r, float g, float b) {
    auto toLinear = [](float c) { return std::pow(clampf(c, 0.0f, 1.0f), 2.2f); };
    return {toLinear(r), toLinear(g), toLinear(b)};
}

float noise2(float x, float z, int seedOffset) {
    // Bilinear value noise; good enough for snow dunes and branch wobble.
    const int xi = static_cast<int>(std::floor(x));
    const int zi = static_cast<int>(std::floor(z));
    const float fx = x - static_cast<float>(xi);
    const float fz = z - static_cast<float>(zi);
    auto h = [&](int a, int b) {
        return valueHash(static_cast<int>(static_cast<unsigned>(a) * 374761393u +
                                         static_cast<unsigned>(b) * 668265263u +
                                         static_cast<unsigned>(seedOffset) * 2654435761u));
    };
    const float sx = fx * fx * (3.0f - 2.0f * fx);
    const float sz = fz * fz * (3.0f - 2.0f * fz);
    const float a = lerpf(h(xi, zi), h(xi + 1, zi), sx);
    const float b = lerpf(h(xi, zi + 1), h(xi + 1, zi + 1), sx);
    return lerpf(a, b, sz);
}

float groundDisplace(float x, float z) {
    const float r = std::sqrt(x * x + z * z);
    const float far = smoothstepf(1.1f, 6.0f, r);
    const float dunes = 0.34f * noise2(x * 0.11f, z * 0.11f, 3) +
                        0.11f * noise2(x * 0.37f, z * 0.37f, 7) +
                        0.03f * noise2(x * 1.30f, z * 1.30f, 11);
    // A little snow piled up against the pot.
    const float drift = 0.055f * std::exp(-((r - 0.46f) * (r - 0.46f)) / 0.07f);
    return dunes * far + drift;
}

// ----------------------------------------------------------------- themes ----
struct Theme {
    const char* name;
    Vec3 baubles[6];
    int baubleCount;
    Vec3 lights[4];
    int lightCount;
    Vec3 gifts[5];
    int giftCount;
    Vec3 ribbon;
    bool candlelit;    // real candles instead of an electric string
    bool strawStars;   // traditional straw stars among the baubles
};

const Theme kThemes[] = {
    {"Classic Red & Gold",
     {srgb(0.78f, 0.06f, 0.07f), srgb(0.92f, 0.70f, 0.22f), srgb(0.95f, 0.93f, 0.88f),
      srgb(0.55f, 0.03f, 0.05f), srgb(0.80f, 0.55f, 0.15f), srgb(0.70f, 0.14f, 0.10f)},
     6,
     {srgb(1.00f, 0.87f, 0.71f), srgb(1.00f, 0.93f, 0.84f), srgb(1.00f, 0.74f, 0.47f),
      srgb(1.00f, 0.89f, 0.76f)},
     4,
     {srgb(0.72f, 0.08f, 0.10f), srgb(0.08f, 0.32f, 0.14f), srgb(0.90f, 0.86f, 0.78f),
      srgb(0.85f, 0.62f, 0.18f), srgb(0.55f, 0.06f, 0.14f)},
     5,
     srgb(0.93f, 0.80f, 0.35f), false, false},

    {"Winter Frost",
     {srgb(0.62f, 0.80f, 0.95f), srgb(0.86f, 0.90f, 0.95f), srgb(0.30f, 0.52f, 0.86f),
      srgb(0.75f, 0.78f, 0.82f), srgb(0.45f, 0.72f, 0.88f), srgb(0.92f, 0.95f, 1.00f)},
     6,
     {srgb(0.72f, 0.88f, 1.00f), srgb(0.90f, 0.96f, 1.00f), srgb(0.45f, 0.65f, 1.00f),
      srgb(0.80f, 0.92f, 1.00f)},
     4,
     {srgb(0.22f, 0.40f, 0.72f), srgb(0.86f, 0.90f, 0.95f), srgb(0.40f, 0.62f, 0.85f),
      srgb(0.60f, 0.68f, 0.78f), srgb(0.14f, 0.26f, 0.50f)},
     5,
     srgb(0.88f, 0.92f, 0.98f), false, false},

    {"Carnival Multicolour",
     {srgb(0.85f, 0.10f, 0.12f), srgb(0.10f, 0.55f, 0.90f), srgb(0.95f, 0.78f, 0.10f),
      srgb(0.15f, 0.65f, 0.25f), srgb(0.80f, 0.15f, 0.70f), srgb(0.95f, 0.45f, 0.08f)},
     6,
     {srgb(1.00f, 0.20f, 0.18f), srgb(0.22f, 0.55f, 1.00f), srgb(1.00f, 0.85f, 0.25f),
      srgb(0.25f, 1.00f, 0.42f)},
     4,
     {srgb(0.90f, 0.18f, 0.20f), srgb(0.14f, 0.52f, 0.88f), srgb(0.95f, 0.80f, 0.15f),
      srgb(0.20f, 0.65f, 0.30f), srgb(0.75f, 0.20f, 0.65f)},
     5,
     srgb(0.95f, 0.95f, 0.95f), false, false},

    {"Rose Gold",
     {srgb(0.93f, 0.62f, 0.60f), srgb(0.86f, 0.52f, 0.38f), srgb(0.96f, 0.90f, 0.86f),
      srgb(0.72f, 0.33f, 0.36f), srgb(0.90f, 0.72f, 0.55f), srgb(0.80f, 0.45f, 0.48f)},
     6,
     {srgb(1.00f, 0.84f, 0.76f), srgb(1.00f, 0.92f, 0.86f), srgb(1.00f, 0.72f, 0.64f),
      srgb(1.00f, 0.88f, 0.80f)},
     4,
     {srgb(0.88f, 0.60f, 0.58f), srgb(0.96f, 0.92f, 0.88f), srgb(0.70f, 0.36f, 0.40f),
      srgb(0.86f, 0.74f, 0.62f), srgb(0.55f, 0.28f, 0.34f)},
     5,
     srgb(0.95f, 0.85f, 0.78f), false, false},

    {"Classical Candlelight",
     // Deep, slightly dusty colours: blown glass and painted wood, not chrome.
     {srgb(0.60f, 0.07f, 0.09f), srgb(0.78f, 0.60f, 0.25f), srgb(0.93f, 0.89f, 0.79f),
      srgb(0.10f, 0.26f, 0.13f), srgb(0.44f, 0.05f, 0.09f), srgb(0.64f, 0.39f, 0.18f)},
     6,
     // Flame colours. A candle sits near 1800 K, warmer than any fairy light.
     {srgb(1.00f, 0.70f, 0.34f), srgb(1.00f, 0.77f, 0.44f), srgb(1.00f, 0.64f, 0.28f),
      srgb(1.00f, 0.74f, 0.39f)},
     4,
     {srgb(0.55f, 0.42f, 0.28f), srgb(0.56f, 0.07f, 0.10f), srgb(0.10f, 0.26f, 0.13f),
      srgb(0.90f, 0.86f, 0.76f), srgb(0.40f, 0.21f, 0.12f)},
     5,
     srgb(0.70f, 0.12f, 0.14f), true, true},
};
constexpr int kThemeCount = static_cast<int>(sizeof(kThemes) / sizeof(kThemes[0]));

// ------------------------------------------------------- generation context --
struct OrnamentSlot {
    Vec3 position;  // a point on the underside of a branch
    Vec3 branchDir;
    float heightFrac = 0.0f;
    float exposure = 1.0f;  // how far out on the branch, 0..1
};

// A spot on the foliage where a light string could rest, kept in cylindrical
// coordinates so the stringing pass can search by angle and height.
struct DrapeAnchor {
    Vec3 position;
    float angle = 0.0f;
    float radial = 0.0f;
};

struct GenContext {
    Rng rng;
    const Theme* theme = nullptr;
    MeshData bark;
    std::vector<Instance> needles;
    std::vector<OrnamentSlot> slots;
    std::vector<DrapeAnchor> drapes;
    float height = 4.4f;
    float radius = 1.5f;
    float needleSpacing = 0.023f;
    int needlesPerStation = 3;
    float needleScale = 1.0f;
    Vec3 needleDark{0, 0, 0};
    Vec3 needleLight{0, 0, 0};
    bool opulent = false;   // the fuller, more heavily dressed tree
};

// Lays needles along a twig segment. `occlusion` fakes the ambient shadowing
// that makes the inside of a real tree read as dark.
void scatterNeedles(GenContext& ctx, const Vec3& a, const Vec3& b, const Vec3& twigDir,
                    float heightFrac, float occlusion, float lengthScale) {
    const float segLen = length(b - a);
    if (segLen < 1e-5f) return;
    const int stations = std::max(1, static_cast<int>(segLen / ctx.needleSpacing));

    for (int s = 0; s < stations; ++s) {
        const float u = (static_cast<float>(s) + ctx.rng.unit()) / static_cast<float>(stations);
        const Vec3 origin = lerp(a, b, u);
        for (int k = 0; k < ctx.needlesPerStation; ++k) {
            // Needles radiate around the twig, swept forward toward its tip.
            const float phi = ctx.rng.range(0.0f, kTwoPi);
            const Vec3 t = perpendicular(twigDir);
            const Vec3 bi = cross(twigDir, t);
            const Vec3 radial = t * std::cos(phi) + bi * std::sin(phi);
            Vec3 dir = normalize(twigDir * ctx.rng.range(0.35f, 0.75f) + radial +
                                 Vec3{0, ctx.rng.range(-0.25f, 0.1f), 0});
            dir = ctx.rng.inCone(dir, 0.22f);

            const float len = ctx.needleScale * lengthScale * ctx.rng.range(0.038f, 0.070f) *
                              (1.0f - 0.25f * heightFrac);
            const float wid = len * ctx.rng.range(0.085f, 0.130f);

            // A fir needle is a flat blade, not a spine: squashing one axis
            // changes the silhouette far more than it costs.
            const Mat4 model =
                translation(origin) * basisAlignY(dir) * scaling({wid, len, wid * 0.45f});

            Material mat;
            const float tint = ctx.rng.unit();
            mat.albedo = lerp(ctx.needleDark, ctx.needleLight, tint * tint) * occlusion;
            mat.roughness = ctx.rng.range(0.62f, 0.90f);
            mat.metallic = 0.0f;
            ctx.needles.push_back(makeInstance(model, mat));
        }
    }
}

// Recursively grows one branch (depth 0) and its twigs (depth 1, 2).
void growBranch(GenContext& ctx, const Vec3& base, const Vec3& dirIn, float len, float radius0,
                int depth, float heightFrac) {
    if (len < 0.025f) return;
    const Vec3 dir = normalize(dirIn);

    const int pathSegs = (depth == 0) ? 10 : (depth == 1 ? 5 : 3);
    const int radialSegs = (depth == 0) ? 7 : (depth == 1 ? 5 : 4);
    // Branches sag under their own weight; lower, longer ones sag more.
    const float sag = len * (depth == 0 ? 0.26f : 0.18f) * (1.0f - 0.55f * heightFrac);
    const float wobbleAmp = len * 0.05f;
    const int wobbleSeed = static_cast<int>(ctx.rng.nextU32() & 0xFFFF);

    const Vec3 side = perpendicular(dir);
    std::vector<geo::PathPoint> path;
    path.reserve(static_cast<std::size_t>(pathSegs + 1));
    for (int i = 0; i <= pathSegs; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(pathSegs);
        Vec3 p = base + dir * (len * t);
        p.y -= sag * t * t;
        p += side * (wobbleAmp * noise1(t * 2.3f, wobbleSeed));
        geo::PathPoint pp;
        pp.position = p;
        pp.radius = radius0 * (1.0f - 0.82f * t) + 0.0022f;
        path.push_back(pp);
    }
    geo::addTube(ctx.bark, path, radialSegs, depth == 0, false, 3.0f);

    // Needles along the twig, plus ornament anchor points on the outer half.
    const float occBase = depth == 0 ? 0.62f : 0.80f;
    for (int i = 0; i + 1 < static_cast<int>(path.size()); ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(pathSegs);
        const float occlusion = occBase + (1.0f - occBase) * t;
        const Vec3 segDir = normalize(path[static_cast<std::size_t>(i + 1)].position -
                                      path[static_cast<std::size_t>(i)].position);
        // The innermost part of a thick branch is bare wood.
        if (depth > 0 || t > 0.18f) {
            scatterNeedles(ctx, path[static_cast<std::size_t>(i)].position,
                           path[static_cast<std::size_t>(i + 1)].position, segDir, heightFrac,
                           occlusion, depth == 0 ? 1.0f : 0.92f);
        }
        // Somewhere the light string could actually rest: on top of the
        // foliage, on the outer half of a branch.
        if (depth <= 1 && t > 0.40f && ctx.rng.chance(0.6f)) {
            const Vec3 rest = lerp(path[static_cast<std::size_t>(i)].position,
                                   path[static_cast<std::size_t>(i + 1)].position, 0.5f) +
                              Vec3{0, 0.045f + 0.035f * ctx.rng.unit(), 0};
            const float rad = std::sqrt(rest.x * rest.x + rest.z * rest.z);
            // Only the outer shell: a string laid on twigs deep inside the tree
            // would disappear, and the strand would wander in and out.
            const float silhouette =
                ctx.radius * std::pow(maxf(0.0f, 1.0f - heightFrac), 0.92f);
            if (rad > silhouette * 0.72f) {
                DrapeAnchor anchor;
                anchor.position = rest;
                anchor.angle = std::atan2(rest.z, rest.x);
                anchor.radial = rad;
                ctx.drapes.push_back(anchor);
            }
        }
        if (depth <= 1 && t > 0.5f && ctx.rng.chance(0.5f)) {
            OrnamentSlot slot;
            slot.position = lerp(path[static_cast<std::size_t>(i)].position,
                                 path[static_cast<std::size_t>(i + 1)].position, 0.5f);
            slot.branchDir = segDir;
            slot.heightFrac = heightFrac;
            slot.exposure = t;
            ctx.slots.push_back(slot);
        }
    }

    if (depth >= 2) return;

    const int children = depth == 0 ? ctx.rng.rangeI(3, 5) : ctx.rng.rangeI(1, 3);
    for (int c = 0; c < children; ++c) {
        const float t = ctx.rng.range(0.25f, 0.92f);
        const Vec3 origin = base + dir * (len * t) - Vec3{0, sag * t * t, 0};
        // Fan the twigs out to the sides of the parent, alternating sides.
        const float yaw = ctx.rng.range(0.5f, 1.15f) * ((c % 2 == 0) ? 1.0f : -1.0f);
        Vec3 childDir = transformDir(rotation({0, 1, 0}, yaw), dir);
        childDir = normalize(childDir + Vec3{0, ctx.rng.range(-0.22f, 0.12f), 0});
        childDir = ctx.rng.inCone(childDir, 0.18f);
        const float childLen = len * (1.0f - t) * ctx.rng.range(0.55f, 0.95f);
        growBranch(ctx, origin, childDir, childLen, radius0 * 0.55f, depth + 1, heightFrac);
    }
}

// Angle difference wrapped into [-pi, pi].
float wrapPi(float a) {
    a = std::fmod(a + kPi, kTwoPi);
    if (a < 0.0f) a += kTwoPi;
    return a - kPi;
}

// Hangs the light string the way a person actually does it: pick real branch
// points to rest it on, following a loose descending spiral, then let each span
// between two supports sag under its own weight. The result is irregular
// because the branches are, which is what a geometric helix can never look like.
std::vector<Vec3> drapeLightString(GenContext& ctx, float height, float radius) {
    std::vector<Vec3> curve;
    if (ctx.drapes.size() < 12) return curve;

    const float turns = ctx.rng.range(6.5f, 9.5f);
    const float supportsPerTurn = ctx.rng.range(7.0f, 10.0f);
    const int supports =
        std::max(10, static_cast<int>(std::lround(turns * supportsPerTurn)));
    const float startAngle = ctx.rng.range(0.0f, kTwoPi);
    const float yTop = height * 0.90f;
    const float yBottom = height * 0.13f;

    std::vector<char> used(ctx.drapes.size(), 0);
    std::vector<Vec3> anchors;
    anchors.reserve(static_cast<std::size_t>(supports));

    for (int i = 0; i < supports; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(supports - 1);
        const float targetY = lerpf(yTop, yBottom, u);
        const float targetAngle = startAngle + turns * kTwoPi * u;
        const float expectedR =
            radius * std::pow(maxf(0.0f, 1.0f - targetY / height), 0.92f);

        // How far the guide moved since the last support: the span we would
        // like the next one to be, so the strand stays evenly strung.
        const float stepArc = (turns * kTwoPi / static_cast<float>(supports - 1)) * expectedR;
        const float stepY = (yTop - yBottom) / static_cast<float>(supports - 1);
        const float idealSpan = std::sqrt(stepArc * stepArc + stepY * stepY);

        // Nearest unused branch point to where the spiral wants to be. Costs are
        // all in metres so the terms are directly comparable.
        int best = -1;
        float bestCost = 1e30f;
        for (std::size_t k = 0; k < ctx.drapes.size(); ++k) {
            if (used[k]) continue;
            const DrapeAnchor& a = ctx.drapes[k];
            const float alongArc = wrapPi(a.angle - targetAngle) * maxf(a.radial, 0.15f);
            const float dY = a.position.y - targetY;
            // Strongly prefer the outside of the tree, where a real string hangs.
            const float inset = maxf(0.0f, expectedR - a.radial);
            float cost = alongArc * alongArc + 4.0f * dY * dY + 9.0f * inset * inset;
            // Hold the spans even, or the strand reads as scattered dots rather
            // than one continuous string.
            if (!anchors.empty()) {
                const float span = length(a.position - anchors.back()) - idealSpan;
                cost += 3.0f * span * span;
            }
            if (cost < bestCost) {
                bestCost = cost;
                best = static_cast<int>(k);
            }
        }
        // Nothing suitable nearby (a gap in the foliage): skip this support and
        // let the neighbouring span stretch across instead.
        if (best < 0 || bestCost > 1.2f) continue;
        used[static_cast<std::size_t>(best)] = 1;
        anchors.push_back(ctx.drapes[static_cast<std::size_t>(best)].position);
    }
    if (anchors.size() < 3) return curve;

    // A parabola is within a few percent of a true catenary over spans this
    // short, and costs a fraction of the maths.
    const float sagScale = ctx.rng.range(0.20f, 0.32f);
    const int perSpan = 9;
    for (std::size_t i = 0; i + 1 < anchors.size(); ++i) {
        const Vec3 a = anchors[i];
        const Vec3 b = anchors[i + 1];
        const float span = length(b - a);
        if (span < 0.02f) continue;
        const float sag = minf(span * sagScale * ctx.rng.range(0.75f, 1.3f), 0.26f);

        const Vec3 mid = (a + b) * 0.5f;
        const float midR = std::sqrt(mid.x * mid.x + mid.z * mid.z);
        const Vec3 outward =
            midR > 1e-3f ? Vec3{mid.x / midR, 0.0f, mid.z / midR} : Vec3{0, 0, 0};

        for (int k = 0; k < perSpan; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(perSpan);
            Vec3 p = lerp(a, b, t);
            const float droop = 4.0f * t * (1.0f - t);
            p.y -= sag * droop;
            // Hanging free of the branch, the loop swings clear of the tree too.
            p += outward * (sag * 0.30f * droop);
            curve.push_back(p);
        }
    }
    curve.push_back(anchors.back());
    return curve;
}

std::vector<Vec3> resampleByArcLength(const std::vector<Vec3>& pts, float spacing) {
    std::vector<Vec3> out;
    if (pts.size() < 2) return out;
    out.push_back(pts.front());
    float carried = 0.0f;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        Vec3 a = pts[i - 1];
        const Vec3 b = pts[i];
        float segLen = length(b - a);
        while (carried + segLen >= spacing) {
            const float need = spacing - carried;
            a = lerp(a, b, need / segLen);
            out.push_back(a);
            segLen -= need;
            carried = 0.0f;
        }
        carried += segLen;
    }
    return out;
}

}  // namespace

// Orientation whose +Z axis points away from the trunk, so a flat ornament
// faces out of the tree.
Mat4 facingOutward(const Vec3& position) {
    Vec3 fwd{position.x, 0.0f, position.z};
    fwd = (lengthSq(fwd) > 1e-6f) ? normalize(fwd) : Vec3{0, 0, 1};
    const Vec3 right = normalize(cross(Vec3{0, 1, 0}, fwd));
    const Vec3 up = cross(fwd, right);
    Mat4 m;
    m.at(0, 0) = right.x; m.at(0, 1) = right.y; m.at(0, 2) = right.z;
    m.at(1, 0) = up.x;    m.at(1, 1) = up.y;    m.at(1, 2) = up.z;
    m.at(2, 0) = fwd.x;   m.at(2, 1) = fwd.y;   m.at(2, 2) = fwd.z;
    return m;
}

// An electric string: drape it over the branches and bead it with bulbs.
void stringElectricLights(GenContext& ctx, const Theme& theme, TreeScene& scene, float H, float R) {
    geo::addSphere(scene.bulbs.proto, identity(), 1.0f, 12, 8);

    const std::vector<Vec3> dense = drapeLightString(ctx, H, R);
    if (dense.size() < 3) return;

    // Thin dark cable running the whole draped length.
    std::vector<geo::PathPoint> cable;
    cable.reserve(dense.size());
    for (const Vec3& p : dense) cable.push_back({p, 0.006f});
    geo::addTube(scene.wire.data, cable, 5, false, false, 8.0f);
    scene.wire.material.albedo = srgb(0.06f, 0.07f, 0.06f);
    scene.wire.material.roughness = 0.55f;

    // Space the bulbs by the finished strand length rather than a fixed step,
    // so the count lands in range whatever the tree size and however far the
    // drape wandered, and never runs into the kMaxLights cap.
    float strandLength = 0.0f;
    for (std::size_t i = 1; i < dense.size(); ++i) strandLength += length(dense[i] - dense[i - 1]);
    // Kept clear of kMaxLights even at the top of the opulent range; the
    // loop below stops at the cap in any case.
    const int targetBulbs = ctx.opulent ? ctx.rng.rangeI(250, 300) : ctx.rng.rangeI(190, 260);
    const float spacing = clampf(strandLength / static_cast<float>(targetBulbs), 0.11f, 0.26f);
    const std::vector<Vec3> bulbPts = resampleByArcLength(dense, spacing);

    const bool multicolour = ctx.rng.chance(0.55f);
    const float baseIntensity = ctx.rng.range(0.20f, 0.30f);
    const int colourIdx = ctx.rng.rangeI(0, theme.lightCount - 1);

    for (std::size_t i = 0;
         i < bulbPts.size() && scene.lights.size() + 1 < static_cast<std::size_t>(kMaxLights); ++i) {
        const Vec3 p = bulbPts[i];
        const Vec3 colour =
            multicolour ? theme.lights[ctx.rng.nextU32() % static_cast<unsigned>(theme.lightCount)]
                        : theme.lights[colourIdx];

        PointLight light;
        light.position = p;
        light.color = colour;
        light.intensity = baseIntensity * ctx.rng.range(0.85f, 1.15f);
        light.radius = ctx.rng.range(1.15f, 1.65f);
        light.twinklePhase = ctx.rng.range(0.0f, kTwoPi);
        light.twinkleSpeed = ctx.rng.range(0.6f, 2.4f);
        light.twinkleDepth = ctx.rng.range(0.12f, 0.45f);
        scene.lights.push_back(light);

        Material mat;
        mat.albedo = colour * 0.3f;
        mat.roughness = 0.18f;
        mat.metallic = 0.0f;
        mat.emissive = colour * 2.2f;
        const float br = ctx.rng.range(0.019f, 0.027f);
        scene.bulbs.instances.push_back(
            makeInstance(translation(p) * scaling({br, br * 1.25f, br}), mat));
    }
}

// Real wax candles, clipped upright to the branch tips. Two dozen light
// sources instead of two hundred, so each one carries far more of the scene.
void placeCandles(GenContext& ctx, const Theme& theme, TreeScene& scene) {
    geo::addFlame(scene.bulbs.proto, 8, 12);
    // Wax body: a unit cylinder, very slightly narrower at the top.
    const std::vector<geo::PathPoint> wax = {
        {{0, 0, 0}, 1.0f}, {{0, 0.55f, 0}, 1.0f}, {{0, 1, 0}, 0.93f}};
    geo::addTube(scene.candles.proto, wax, 12, true, true, 1.0f);

    Material holderMat;
    holderMat.albedo = srgb(0.82f, 0.71f, 0.41f);
    holderMat.metallic = 1.0f;
    holderMat.roughness = 0.32f;

    const std::size_t count = ctx.drapes.size();
    if (count == 0) return;

    const int wanted = ctx.rng.rangeI(24, 36);
    const float minSpacing = 0.34f;
    std::vector<Vec3> placed;
    placed.reserve(static_cast<std::size_t>(wanted));

    // Walk the anchors in a scattered order so the candles do not all end up
    // on one side of the tree.
    for (std::size_t step = 0; step < count && static_cast<int>(placed.size()) < wanted; ++step) {
        const DrapeAnchor& anchor = ctx.drapes[(step * 7919) % count];
        const float heightFrac = anchor.position.y / maxf(ctx.height, 1e-3f);
        if (heightFrac < 0.12f || heightFrac > 0.90f) continue;

        // A candle needs clear air above it, so only the outermost part of a
        // branch will do: the whorl above is shorter and cannot overhang it.
        const float silhouette = ctx.radius * std::pow(maxf(0.0f, 1.0f - heightFrac), 0.92f);
        if (anchor.radial < silhouette * 0.84f) continue;

        bool clash = false;
        for (const Vec3& p : placed) {
            if (lengthSq(p - anchor.position) < minSpacing * minSpacing) {
                clash = true;
                break;
            }
        }
        if (clash) continue;
        if (scene.lights.size() + 1 >= static_cast<std::size_t>(kMaxLights)) break;
        placed.push_back(anchor.position);

        const Vec3 base = anchor.position;
        const float cr = ctx.rng.range(0.016f, 0.021f);  // candle radius
        const float ch = ctx.rng.range(0.085f, 0.135f);  // burnt down by varying amounts
        const float fh = ctx.rng.range(0.042f, 0.060f);  // flame height
        const float fr = fh * ctx.rng.range(0.26f, 0.34f);

        // Brass drip pan: the instanced sphere squashed into a dish.
        scene.baubles.instances.push_back(makeInstance(
            translation(base) * scaling({cr * 2.0f, cr * 0.45f, cr * 2.0f}), holderMat));

        Material waxMat;
        waxMat.albedo = ctx.rng.chance(0.72f) ? srgb(0.94f, 0.90f, 0.80f)    // ivory
                                              : srgb(0.62f, 0.09f, 0.10f);   // deep red
        waxMat.roughness = 0.55f;
        waxMat.metallic = 0.0f;
        const Vec3 waxBase = base + Vec3{0, cr * 0.3f, 0};
        scene.candles.instances.push_back(
            makeInstance(translation(waxBase) * scaling({cr, ch, cr}), waxMat));

        const Vec3 flameBase = waxBase + Vec3{0, ch + 0.004f, 0};
        const Vec3 colour = theme.lights[ctx.rng.nextU32() % static_cast<unsigned>(theme.lightCount)];

        PointLight light;
        light.position = flameBase + Vec3{0, fh * 0.45f, 0};
        light.color = colour;
        light.intensity = ctx.rng.range(1.0f, 1.5f);
        light.radius = ctx.rng.range(2.1f, 2.8f);
        light.twinklePhase = ctx.rng.range(0.0f, kTwoPi);
        light.twinkleSpeed = ctx.rng.range(2.2f, 4.5f);  // unused: the flame model drives it
        light.twinkleDepth = ctx.rng.range(0.26f, 0.50f);
        scene.lights.push_back(light);

        Material flameMat;
        flameMat.albedo = colour * 0.2f;
        flameMat.roughness = 0.4f;
        flameMat.metallic = 0.0f;
        flameMat.emissive = colour * 9.0f;
        scene.bulbs.instances.push_back(
            makeInstance(translation(flameBase) * scaling({fr, fh, fr}), flameMat));

        // The renderer rebuilds this transform every frame so the flame dances.
        FlameAnim anim;
        anim.base = flameBase;
        anim.radius = fr;
        anim.height = fh;
        anim.phase = ctx.rng.range(0.0f, kTwoPi);
        anim.speed = ctx.rng.range(0.75f, 1.45f);
        scene.flames.push_back(anim);
    }
}

std::size_t TreeScene::triangleCount() const {
    auto tris = [](const MeshData& d) { return d.indices.size() / 3; };
    std::size_t total = tris(bark.data) + tris(wire.data) + tris(star.data) +
                        tris(pot.data) + tris(ground.data);
    total += tris(needles.proto) * needles.instances.size();
    total += tris(baubles.proto) * baubles.instances.size();
    total += tris(bulbs.proto) * bulbs.instances.size();
    total += tris(candles.proto) * candles.instances.size();
    total += tris(strawStars.proto) * strawStars.instances.size();
    total += tris(gifts.proto) * gifts.instances.size();
    return total;
}

int themeCount() { return kThemeCount; }

const char* themeName(int index) {
    if (index < 0 || index >= kThemeCount) return "";
    return kThemes[index].name;
}

int findTheme(const std::string& nameOrIndex) {
    if (nameOrIndex.empty()) return -1;
    // A bare number selects by position.
    if (nameOrIndex.find_first_not_of("0123456789") == std::string::npos) {
        const int index = std::atoi(nameOrIndex.c_str());
        return (index >= 0 && index < kThemeCount) ? index : -1;
    }
    auto lower = [](std::string v) {
        for (char& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return v;
    };
    const std::string needle = lower(nameOrIndex);
    for (int i = 0; i < kThemeCount; ++i) {
        if (lower(kThemes[i].name).rfind(needle, 0) == 0) return i;
    }
    // Fall back to a contains-match so "candle" or "frost" also work.
    for (int i = 0; i < kThemeCount; ++i) {
        if (lower(kThemes[i].name).find(needle) != std::string::npos) return i;
    }
    return -1;
}

TreeScene generateScene(std::uint64_t seed, int themeOverride, bool opulent) {
    TreeScene scene;
    scene.seed = seed;

    GenContext ctx;
    ctx.rng.reseed(seed);
    ctx.opulent = opulent;   // read all over the generation below

    const unsigned pick = ctx.rng.nextU32();  // drawn either way, so the seed
                                              // produces the same tree shape
    const Theme& theme = (themeOverride >= 0 && themeOverride < kThemeCount)
                             ? kThemes[themeOverride]
                             : kThemes[pick % static_cast<unsigned>(kThemeCount)];
    ctx.theme = &theme;
    scene.themeName = theme.name;

    // ------------------------------------------------------- tree parameters --
    const float H = ctx.rng.range(3.9f, 5.1f);
    const float R = H * ctx.rng.range(0.30f, 0.37f);
    const int whorls = ctx.opulent ? ctx.rng.rangeI(29, 35) : ctx.rng.rangeI(26, 34);
    const int branchesBase = ctx.opulent ? ctx.rng.rangeI(8, 10) : ctx.rng.rangeI(7, 9);
    ctx.height = H;
    ctx.radius = R;
    ctx.needleSpacing =
        ctx.opulent ? ctx.rng.range(0.0080f, 0.0104f) : ctx.rng.range(0.0085f, 0.0115f);
    ctx.needlesPerStation = ctx.opulent ? ctx.rng.rangeI(6, 8) : ctx.rng.rangeI(5, 7);
    ctx.needleScale = ctx.rng.range(0.92f, 1.12f);

    // Fir green varies a little per tree: some bluish, some yellow-green.
    const float hueShift = ctx.rng.range(-1.0f, 1.0f);
    ctx.needleDark = srgb(0.042f + 0.028f * maxf(0.0f, hueShift), 0.125f,
                          0.070f + 0.040f * maxf(0.0f, -hueShift));
    ctx.needleLight = srgb(0.125f + 0.075f * maxf(0.0f, hueShift), 0.335f,
                           0.155f + 0.075f * maxf(0.0f, -hueShift));

    scene.height = H;
    scene.radius = R;

    // ------------------------------------------------------------- the trunk --
    const int trunkSegs = 26;
    const int trunkWobble = static_cast<int>(ctx.rng.nextU32() & 0xFFFF);
    const float lean = ctx.rng.range(0.0f, 0.045f);
    const float leanDir = ctx.rng.range(0.0f, kTwoPi);
    std::vector<geo::PathPoint> trunk;
    trunk.reserve(static_cast<std::size_t>(trunkSegs + 1));
    for (int i = 0; i <= trunkSegs; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(trunkSegs);
        geo::PathPoint p;
        const float bend = lean * t * t * H;
        p.position = {std::cos(leanDir) * bend + noise1(t * 2.0f, trunkWobble) * 0.035f * t * H,
                      t * H * 0.99f,
                      std::sin(leanDir) * bend + noise1(t * 2.0f, trunkWobble + 31) * 0.035f * t * H};
        p.radius = lerpf(0.085f, 0.012f, std::pow(t, 0.75f));
        trunk.push_back(p);
    }
    geo::addTube(ctx.bark, trunk, 10, true, true, 4.0f);

    auto trunkPointAt = [&](float t) {
        const float ft = clampf(t, 0.0f, 1.0f) * static_cast<float>(trunkSegs);
        const int i = std::min(trunkSegs - 1, static_cast<int>(ft));
        return lerp(trunk[static_cast<std::size_t>(i)].position,
                    trunk[static_cast<std::size_t>(i + 1)].position, ft - static_cast<float>(i));
    };

    // ------------------------------------------------------------- branches ---
    const float goldenAngle = 2.39996323f;
    for (int w = 0; w < whorls; ++w) {
        const float t = (static_cast<float>(w) + 0.5f) / static_cast<float>(whorls);
        const float y = lerpf(0.075f, 0.985f, t);
        const Vec3 origin = trunkPointAt(y);

        // Classic conifer silhouette: nearly linear taper with a slight belly.
        const float layerRadius = R * std::pow(1.0f - t, 0.92f) * ctx.rng.range(0.9f, 1.08f);
        if (layerRadius < 0.03f) continue;

        const int count = std::max(3, static_cast<int>(std::lround(
                                          static_cast<float>(branchesBase) * (1.0f - 0.42f * t))) +
                                          ctx.rng.rangeI(-1, 1));
        const float phase = static_cast<float>(w) * goldenAngle + ctx.rng.sym(0.25f);

        for (int b = 0; b < count; ++b) {
            const float ang = phase + kTwoPi * static_cast<float>(b) / static_cast<float>(count) +
                              ctx.rng.sym(0.18f);
            // Lower branches sit almost level, upper ones sweep upward.
            const float pitch = lerpf(-0.14f, 0.52f, std::pow(t, 1.3f)) + ctx.rng.sym(0.1f);
            const Vec3 dir = normalize(Vec3{std::cos(ang) * std::cos(pitch), std::sin(pitch),
                                            std::sin(ang) * std::cos(pitch)});
            const float len = layerRadius * ctx.rng.range(0.88f, 1.12f);
            const float rad = lerpf(0.022f, 0.006f, t) * ctx.rng.range(0.85f, 1.15f);
            growBranch(ctx, origin + dir * (0.04f), dir, len, rad, 0, t);
        }
    }

    scene.bark.data = std::move(ctx.bark);
    scene.bark.material.albedo = srgb(0.21f, 0.14f, 0.085f);
    scene.bark.material.roughness = 0.85f;
    scene.bark.material.metallic = 0.0f;

    scene.needles.instances = std::move(ctx.needles);
    geo::addNeedle(scene.needles.proto);

    // --------------------------------------------------------------- baubles --
    geo::addSphere(scene.baubles.proto, identity(), 1.0f, 20, 14);
    {
        std::vector<OrnamentSlot>& slots = ctx.slots;
        // Prefer well-exposed slots: they read as hanging on the outside.
        std::vector<std::size_t> order(slots.size());
        for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
        for (std::size_t i = order.size(); i > 1; --i) {
            std::swap(order[i - 1], order[ctx.rng.nextU32() % static_cast<unsigned>(i)]);
        }

        const int wanted = ctx.opulent ? ctx.rng.rangeI(100, 132) : ctx.rng.rangeI(48, 72);
        int placed = 0;
        std::vector<Vec3> taken;
        for (std::size_t idx : order) {
            if (placed >= wanted) break;
            const OrnamentSlot& s = slots[idx];
            if (s.exposure < 0.56f) continue;
            if (s.heightFrac > 0.93f) continue;

            const float r = ctx.rng.range(0.055f, 0.105f) * (1.0f - 0.3f * s.heightFrac);
            const Vec3 pos = s.position - Vec3{0, r + 0.035f, 0};

            bool tooClose = false;
            for (const Vec3& p : taken) {
                if (lengthSq(p - pos) < (r * 2.6f) * (r * 2.6f)) { tooClose = true; break; }
            }
            if (tooClose) continue;
            taken.push_back(pos);
            ++placed;

            Material mat;
            mat.albedo = theme.baubles[ctx.rng.nextU32() % static_cast<unsigned>(theme.baubleCount)];
            if (ctx.rng.chance(0.72f)) {           // glossy metallic bauble
                mat.metallic = ctx.rng.range(0.85f, 1.0f);
                mat.roughness = ctx.rng.range(0.06f, 0.22f);
            } else {                                // matte / frosted bauble
                mat.metallic = ctx.rng.range(0.0f, 0.15f);
                mat.roughness = ctx.rng.range(0.35f, 0.6f);
            }
            // Baubles are very slightly oblate, like real blown glass.
            const Mat4 model = translation(pos) * scaling({r, r * ctx.rng.range(0.94f, 1.04f), r});
            scene.baubles.instances.push_back(makeInstance(model, mat));

            // Metal cap and hook on top.
            Material capMat;
            capMat.albedo = srgb(0.85f, 0.78f, 0.55f);
            capMat.metallic = 1.0f;
            capMat.roughness = 0.28f;
            const Mat4 cap = translation(pos + Vec3{0, r * 0.93f, 0}) *
                             scaling({r * 0.34f, r * 0.30f, r * 0.34f});
            scene.baubles.instances.push_back(makeInstance(cap, capMat));
        }
    }

    // ------------------------------------------------------------ lighting --
    if (theme.candlelit) {
        placeCandles(ctx, theme, scene);
    } else {
        stringElectricLights(ctx, theme, scene, H, R);
    }

    // --------------------------------------------------------- straw stars --
    if (theme.strawStars && !ctx.slots.empty()) {
        geo::addStar(scene.strawStars.proto, identity(), 6, 1.0f, 0.44f, 0.16f);
        const int wanted = ctx.rng.rangeI(12, 20);
        int placed = 0;
        for (std::size_t step = 0; step < ctx.slots.size() && placed < wanted; ++step) {
            const OrnamentSlot& slot = ctx.slots[(step * 7919) % ctx.slots.size()];
            if (slot.exposure < 0.7f || slot.heightFrac > 0.9f) continue;
            if (!ctx.rng.chance(0.5f)) continue;
            const float r = ctx.rng.range(0.055f, 0.085f);

            Material straw;
            straw.albedo = srgb(0.80f, 0.64f, 0.32f);
            straw.roughness = 0.80f;  // dry straw: no sheen at all
            straw.metallic = 0.0f;
            scene.strawStars.instances.push_back(makeInstance(
                translation(slot.position - Vec3{0, r * 0.7f, 0}) * facingOutward(slot.position) *
                    rotation({0, 0, 1}, ctx.rng.sym(0.5f)) * scaling(Vec3{r}),
                straw));
            ++placed;
        }
    }

    // ------------------------------------------------------------------ star --
    {
        const Vec3 top = trunkPointAt(1.0f);
        const float starScale = ctx.rng.range(0.45f, 0.575f);
        scene.starPosition = top + Vec3{0, 0.17f * starScale, 0};
        const Mat4 xform = translation(scene.starPosition) *
                           rotation({0, 1, 0}, ctx.rng.range(0.0f, kTwoPi)) *
                           rotation({1, 0, 0}, ctx.rng.sym(0.12f)) * scaling(Vec3{starScale});
        geo::addStar(scene.star.data, xform, 5, 0.30f, 0.115f, 0.10f);
        // A single flat star vanishes to a sliver when the random yaw turns it
        // edge-on, so cross it with a second one to make a real 3D topper.
        geo::addStar(scene.star.data, xform * rotation({0, 1, 0}, kPi * 0.5f), 5, 0.30f, 0.115f,
                     0.10f);

        // Short spike connecting the star to the trunk tip.
        std::vector<geo::PathPoint> spike = {{top - Vec3{0, 0.06f, 0}, 0.014f * starScale},
                                             {scene.starPosition, 0.009f * starScale}};
        geo::addTube(scene.star.data, spike, 6, false, false, 1.0f);

        scene.star.material.albedo = srgb(1.0f, 0.86f, 0.52f);
        scene.star.material.metallic = 1.0f;
        scene.star.material.roughness = 0.2f;
        // On a candlelit tree an electrically bright star would give the
        // game away, so the topper is merely gilded and catching the light.
        scene.star.material.emissive = srgb(1.0f, 0.82f, 0.45f) * (theme.candlelit ? 1.1f : 4.5f);

        PointLight starLight;
        starLight.position = scene.starPosition;
        starLight.color = srgb(1.0f, 0.84f, 0.52f);
        starLight.intensity = theme.candlelit ? 0.5f : 1.6f;
        starLight.radius = 3.4f;
        starLight.twinkleSpeed = 0.55f;
        starLight.twinkleDepth = 0.1f;
        starLight.twinklePhase = 0.0f;
        scene.starLightIndex = scene.lights.size();
        scene.lights.push_back(starLight);
    }

    // ------------------------------------------------------------------- pot --
    {
        const float rTop = ctx.rng.range(0.27f, 0.31f);
        const std::vector<geo::PathPoint> pot = {{{0, 0.0f, 0}, rTop * 0.74f},
                                                 {{0, 0.07f, 0}, rTop * 0.82f},
                                                 {{0, 0.15f, 0}, rTop * 0.91f},
                                                 {{0, 0.23f, 0}, rTop * 0.99f},
                                                 {{0, 0.26f, 0}, rTop * 1.06f},
                                                 {{0, 0.285f, 0}, rTop * 1.02f}};
        geo::addTube(scene.pot.data, pot, 28, true, true, 1.0f);
        const bool metalPot = ctx.rng.chance(0.4f);
        scene.pot.material.albedo = metalPot ? srgb(0.68f, 0.62f, 0.52f) : srgb(0.42f, 0.07f, 0.08f);
        scene.pot.material.metallic = metalPot ? 0.9f : 0.05f;
        scene.pot.material.roughness = metalPot ? 0.3f : 0.55f;
    }

    // --------------------------------------------------------------- presents -
    geo::addBox(scene.gifts.proto, identity(), Vec3{0.5f});
    {
        const int gifts = ctx.opulent ? ctx.rng.rangeI(10, 15) : ctx.rng.rangeI(5, 9);
        std::vector<Vec3> placed;
        for (int g = 0; g < gifts; ++g) {
            bool ok = false;
            Vec3 pos{0, 0, 0};
            Vec3 size{0, 0, 0};
            for (int attempt = 0; attempt < 40 && !ok; ++attempt) {
                const float ang = ctx.rng.range(0.0f, kTwoPi);
                const float dist = ctx.rng.range(0.52f, maxf(0.75f, R * 1.25f));
                size = {ctx.rng.range(0.16f, 0.34f), ctx.rng.range(0.12f, 0.26f),
                        ctx.rng.range(0.16f, 0.34f)};
                const float px = std::cos(ang) * dist;
                const float pz = std::sin(ang) * dist;
                pos = {px, groundDisplace(px, pz) + size.y * 0.5f - 0.01f, pz};
                ok = true;
                for (const Vec3& p : placed) {
                    if (lengthSq(Vec3{p.x - pos.x, 0, p.z - pos.z}) < 0.19f) { ok = false; break; }
                }
            }
            if (!ok) continue;
            placed.push_back(pos);

            const float yaw = ctx.rng.range(0.0f, kTwoPi);
            const Mat4 place = translation(pos) * rotation({0, 1, 0}, yaw);

            Material boxMat;
            boxMat.albedo = theme.gifts[ctx.rng.nextU32() % static_cast<unsigned>(theme.giftCount)];
            boxMat.metallic = ctx.rng.chance(0.3f) ? ctx.rng.range(0.6f, 0.95f) : 0.02f;
            boxMat.roughness = ctx.rng.range(0.25f, 0.65f);
            scene.gifts.instances.push_back(makeInstance(place * scaling(size), boxMat));

            Material ribbonMat;
            ribbonMat.albedo = theme.ribbon;
            ribbonMat.metallic = 0.75f;
            ribbonMat.roughness = 0.22f;
            const float rw = minf(size.x, size.z) * 0.22f;
            scene.gifts.instances.push_back(makeInstance(
                place * scaling({rw, size.y * 1.012f, size.z * 1.012f}), ribbonMat));
            scene.gifts.instances.push_back(makeInstance(
                place * scaling({size.x * 1.012f, size.y * 1.012f, rw}), ribbonMat));

            // A two-loop bow on the lid.
            for (int l = 0; l < 2; ++l) {
                const float sign = l == 0 ? 1.0f : -1.0f;
                const Mat4 bow = translation(pos + Vec3{0, size.y * 0.5f + rw * 0.55f, 0}) *
                                 rotation({0, 1, 0}, yaw + sign * 0.6f) *
                                 scaling({rw * 2.6f, rw * 0.8f, rw * 0.9f});
                scene.gifts.instances.push_back(makeInstance(bow, ribbonMat));
            }
        }
    }

    // ----------------------------------------------------------------- ground -
    geo::addGrid(scene.ground.data, 90.0f, 240, &groundDisplace);
    scene.ground.material.albedo = srgb(0.86f, 0.89f, 0.95f);
    scene.ground.material.roughness = 0.82f;
    scene.ground.material.metallic = 0.0f;

    return scene;
}

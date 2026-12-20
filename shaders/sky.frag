#version 460 core
// The world beyond the clearing: a snow-covered pine forest in silhouette
// along the horizon, fog above it, and a nativity play acted out in that fog
// in abstract silhouette, changing scene with the verses of the song.
//
// Everything is a function of the view direction, so it behaves like a skybox:
// the camera can move anywhere in the clearing and the world stays put.

#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 oColor;

uniform mat4  uInvViewProj;
uniform vec3  uCameraPos;
uniform vec3  uMoonDir;
uniform vec3  uZenithColor;
uniform vec3  uHorizonColor;
uniform float uTime;
uniform float uStarIntensity;

// Scenes of the play; must match the Backdrop enum in show.h.
#define BACKDROP_STARRY        0
#define BACKDROP_ANNUNCIATION  1
#define BACKDROP_JOURNEY       2
#define BACKDROP_STABLE        3
#define BACKDROP_SHEPHERDS     4
#define BACKDROP_MAGI          5
#define BACKDROP_ADORATION     6

uniform int   uBackdropFrom;
uniform int   uBackdropTo;
uniform float uBackdropMix;

// One motif unit is this many radians of view angle, on BOTH axes, so nothing
// comes out stretched.
#define kMotifUnit 0.6
// The play repeats around the horizon so a scene is always in shot. One
// tableau is about 31 degrees wide, so two or three are in view at once and
// they read as a frieze along the treeline rather than as giants.
#define kStageWidth 0.9
// The great star keeps its own, much wider spacing: at this width there is
// almost always exactly one of them in shot.
#define kStarStride 2.0

vec3 rayDirection(vec2 uv) {
    vec4 clip = vec4(uv * 2.0 - 1.0, 1.0, 1.0);
    vec4 world = uInvViewProj * clip;
    return normalize(world.xyz / world.w - uCameraPos);
}

// ---------------------------------------------------------------- forest ----
// Skyline of one belt of firs. `azimuth` is in turns, so it repeats seamlessly
// all the way around the horizon.
float pineSkyline(float azimuth, float density, float scale, float seed) {
    const float cell = azimuth * density;
    const float index = floor(cell);
    const float frac = cell - index;

    float height = 0.0;
    // Look at the neighbours too, so wide trees can overlap their cell edges.
    for (int o = -1; o <= 1; ++o) {
        const float id = index + float(o);
        const vec3 r = hash33(vec3(id, seed, 3.0));
        const float centre = float(o) + 0.25 + r.x * 0.5;
        const float halfWidth = 0.20 + r.y * 0.20;
        const float treeTop = scale * (0.60 + r.z * 0.80);
        const float d = abs(frac - centre) / halfWidth;
        if (d > 1.0) continue;
        // Concave sides sweeping out to the base: that is what separates a fir
        // from a pyramid. A power below 1 bulges the sides out instead, which
        // is exactly what made the first attempt look like a bent pyramid.
        float h = treeTop * pow(1.0 - d, 1.4);
        // Tiers of branches notch the outline.
        h *= 1.0 - 0.075 * abs(sin(d * 8.0 + r.x * 4.0));
        height = max(height, h);
    }
    return height;
}

// ------------------------------------------------------ drawing primitives --
float softCircle(vec2 p, vec2 c, float r) {
    return smoothstep(r, r * 0.35, length(p - c));
}

float softCapsule(vec2 p, vec2 a, vec2 b, float r) {
    const vec2 pa = p - a;
    const vec2 ba = b - a;
    const float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return smoothstep(r, r * 0.35, length(pa - ba * h));
}

// A robed figure standing on y = 0. Deliberately crude: these are players in a
// nativity play seen through fog, not portraits.
float robedFigure(vec2 p, float h, float lean, float armsUp) {
    p.x -= p.y * lean;
    float m = softCircle(p, vec2(0.0, h * 0.86), h * 0.125);

    // The robe widens towards the hem.
    const float t = clamp(p.y / (h * 0.74), 0.0, 1.0);
    const float w = h * (0.060 + 0.150 * (1.0 - t));
    float body = smoothstep(w, w * 0.35, abs(p.x));
    body *= smoothstep(h * 0.78, h * 0.71, p.y);
    body *= smoothstep(-0.004, 0.014, p.y);
    m = max(m, body);

    const vec2 shoulder = vec2(0.0, h * 0.66);
    m = max(m, softCapsule(p, shoulder, shoulder + vec2(-h * 0.26, armsUp * h * 0.34 - h * 0.08),
                           h * 0.046));
    m = max(m, softCapsule(p, shoulder, shoulder + vec2(h * 0.26, armsUp * h * 0.34 - h * 0.08),
                           h * 0.046));
    return clamp(m, 0.0, 1.0);
}

float angelWings(vec2 p, float h) {
    float m = 0.0;
    for (int i = 0; i < 2; ++i) {
        const float s = (i == 0) ? -1.0 : 1.0;
        for (int k = 0; k < 3; ++k) {
            const float f = float(k);
            m = max(m, softCapsule(p, vec2(s * h * 0.06, h * 0.56),
                                   vec2(s * h * (0.26 + 0.13 * f), h * (0.60 + 0.18 * f)),
                                   h * 0.050));
        }
    }
    return m;
}

// A four-legged animal: a donkey when tall, a sheep when small.
float beast(vec2 p, float h, float headUp) {
    float m = smoothstep(h * 0.30, h * 0.13,
                         length((p - vec2(0.0, h * 0.55)) * vec2(0.60, 1.0)));
    for (int i = 0; i < 4; ++i) {
        const float x = (float(i) - 1.5) * h * 0.21;
        m = max(m, softCapsule(p, vec2(x, h * 0.45), vec2(x, 0.0), h * 0.045));
    }
    const vec2 neck = vec2(h * 0.36, h * 0.66);
    m = max(m, softCapsule(p, vec2(h * 0.20, h * 0.56), neck, h * 0.072));
    m = max(m, softCircle(p, neck + vec2(h * 0.14, headUp * h * 0.20 - h * 0.03), h * 0.105));
    return clamp(m, 0.0, 1.0);
}

// The manger, with the child as a soft radiance resting in it.
float manger(vec2 p, float h) {
    const float t = clamp(p.y / (h * 0.42), 0.0, 1.0);
    const float w = h * (0.30 + 0.14 * t);
    float m = smoothstep(w, w - h * 0.06, abs(p.x));
    m *= smoothstep(h * 0.44, h * 0.38, p.y);
    m *= smoothstep(-0.004, 0.014, p.y);
    m = max(m, softCapsule(p, vec2(-h * 0.26, 0.0), vec2(h * 0.12, h * 0.30), h * 0.042));
    m = max(m, softCapsule(p, vec2(h * 0.26, 0.0), vec2(-h * 0.12, h * 0.30), h * 0.042));
    m = max(m, softCircle(p, vec2(0.0, h * 0.54), h * 0.15));
    return clamp(m, 0.0, 1.0);
}

// ------------------------------------------------------------- the night ----
// Scattered stars. The placement is jittered inside each cell: putting one in
// the middle of every cell, as the first version did, lines them up in rows.
float starField(vec2 p, float time) {
    float m = 0.0;
    for (int layer = 0; layer < 2; ++layer) {
        const float k = (layer == 0) ? 5.0 : 9.0;
        const vec2 cell = floor(p * k);
        const vec2 f = fract(p * k);
        const vec3 r = hash33(vec3(cell, 37.0 + float(layer) * 13.0));
        if (r.x < 0.56) continue;
        const vec3 r2 = hash33(vec3(cell, 91.0 + float(layer) * 7.0));

        const vec2 at = vec2(0.12 + 0.76 * r.y, 0.12 + 0.76 * r.z);
        const vec2 q = f - at;
        const float size = 0.040 + 0.048 * r2.x;
        const float twinkle = 0.5 + 0.5 * sin(time * (0.7 + r2.y * 1.7) + r2.z * 6.2831853);

        const vec2 a = abs(q);
        const float ray = min(a.x, a.y) * 3.0 + max(a.x, a.y);
        m = max(m, smoothstep(size, size * 0.12, ray) * (0.40 + 0.60 * twinkle));
    }
    return m;
}

// The one great star the whole play happens under.
float bethlehemStar(vec2 p, vec2 c, float r, float time) {
    const vec2 q = p - c;
    const float twinkle = 0.72 + 0.28 * sin(time * 1.15) * sin(time * 0.47 + 1.3);
    float m = smoothstep(r * 0.60, r * 0.10, length(q));

    const vec2 d45 = vec2(q.x + q.y, q.x - q.y) * 0.70710678;
    m = max(m, smoothstep(r * 0.20, 0.0, abs(q.x)) * smoothstep(r * 3.0, 0.0, abs(q.y)));
    m = max(m, smoothstep(r * 0.20, 0.0, abs(q.y)) * smoothstep(r * 3.0, 0.0, abs(q.x)));
    m = max(m, smoothstep(r * 0.11, 0.0, abs(d45.x)) * smoothstep(r * 1.5, 0.0, abs(d45.y)) * 0.8);
    m = max(m, smoothstep(r * 0.11, 0.0, abs(d45.y)) * smoothstep(r * 1.5, 0.0, abs(d45.x)) * 0.8);
    return clamp(m, 0.0, 1.0) * twinkle;
}

// --------------------------------------------------------------- the play ---
// The players of one scene, on a stage that repeats around the horizon.
float players(int scene, vec2 p, float time) {
    if (scene == BACKDROP_STARRY) return 0.0;   // the sky alone

    const float id = floor(p.x / kStageWidth);
    // The players stand just above the treeline.
    vec2 f = vec2((fract(p.x / kStageWidth) - 0.5) * kStageWidth, p.y + 0.075);
    f.x += sin(time * 0.5 + id * 2.1) * 0.004;

    const float h = 0.12;
    float m = 0.0;

    if (scene == BACKDROP_ANNUNCIATION) {
        // An angel, wings spread, over a figure bowed before it.
        const vec2 a = f - vec2(-0.090, 0.048);
        m = max(m, angelWings(a, h * 1.2));
        m = max(m, robedFigure(a, h * 1.2, 0.0, 0.90));
        m = max(m, robedFigure((f - vec2(0.156, 0.0)) * vec2(1.0, 1.5), h, 0.30, 0.05));

    } else if (scene == BACKDROP_JOURNEY) {
        // Joseph on foot, Mary riding: the long walk to Bethlehem.
        m = max(m, robedFigure(f - vec2(-0.186, 0.0), h, 0.10, 0.0));
        // Joseph walks with a staff, held upright beside him.
        m = max(m, softCapsule(f, vec2(-0.148, 0.0), vec2(-0.136, h * 1.05), 0.0062));
        m = max(m, beast(f - vec2(0.054, 0.0), h * 0.92, 0.15));
        m = max(m, robedFigure(f - vec2(0.060, h * 0.58), h * 0.60, 0.05, 0.0));

    } else if (scene == BACKDROP_STABLE) {
        // The manger, with Mary and Joseph either side of it.
        m = max(m, manger(f, h));
        m = max(m, robedFigure(f - vec2(-0.138, 0.0), h, 0.14, 0.20));
        m = max(m, robedFigure(f - vec2(0.138, 0.0), h, -0.14, 0.20));

    } else if (scene == BACKDROP_SHEPHERDS) {
        // Shepherds with their crooks, and the flock at their feet.
        m = max(m, robedFigure(f - vec2(-0.156, 0.0), h, 0.0, 0.75));
        m = max(m, softCapsule(f, vec2(-0.090, 0.0), vec2(-0.072, h * 1.02), 0.0066));
        m = max(m, robedFigure(f - vec2(0.006, 0.0), h * 0.92, 0.05, 0.30));
        m = max(m, beast(f - vec2(0.174, 0.0), h * 0.46, -0.3));
        m = max(m, beast(f - vec2(0.276, 0.0), h * 0.40, -0.2));

    } else if (scene == BACKDROP_MAGI) {
        // Three crowned travellers bearing gifts.
        for (int i = 0; i < 3; ++i) {
            const float fi = float(i);
            const float x = -0.180 + fi * 0.174;
            const float hh = h * (0.90 + 0.07 * fi);
            m = max(m, robedFigure(f - vec2(x, 0.0), hh, 0.08, 0.0));
            // A band of a crown across the brow.
            m = max(m, softCapsule(f, vec2(x - hh * 0.13, hh * 0.99),
                                   vec2(x + hh * 0.13, hh * 0.99), hh * 0.038));
            // The gift carried at the hip.
            m = max(m, softCircle(f, vec2(x + hh * 0.26, hh * 0.44), hh * 0.075));
        }

    } else if (scene == BACKDROP_ADORATION) {
        // Everyone gathered around the manger at last.
        m = max(m, manger(f, h * 0.88));
        m = max(m, robedFigure(f - vec2(-0.126, 0.0), h, 0.16, 0.55));
        m = max(m, robedFigure(f - vec2(0.126, 0.0), h, -0.16, 0.55));
        m = max(m, robedFigure(f - vec2(-0.264, 0.0), h * 0.86, 0.06, 0.80));
        m = max(m, robedFigure(f - vec2(0.264, 0.0), h * 0.86, -0.06, 0.80));
    }
    return clamp(m, 0.0, 1.0);
}

void main() {
    const vec3 dir = rayDirection(vUV);
    const float height = clamp(dir.y, -1.0, 1.0);
    // Azimuth in turns, so everything tiles seamlessly around the horizon.
    const float azimuth = atan(dir.z, dir.x) * (0.5 / PI) + 0.5;

    // ---- fog column: dense and pale low down, deep blue overhead ----------
    const float up = pow(clamp(height * 0.5 + 0.5, 0.0, 1.0), 0.55);
    vec3 sky = mix(uHorizonColor, uZenithColor, up);
    const float fogBank = exp(-max(height, 0.0) * 9.0);
    const vec3 fogColor = uHorizonColor * 1.5 + vec3(0.012, 0.016, 0.026);
    sky = mix(sky, fogColor, fogBank * 0.85);

    // Moon, heavily diffused by the fog.
    const float moonDot = dot(dir, uMoonDir);
    sky += vec3(1.0, 0.98, 0.92) * smoothstep(0.9993, 0.9999, moonDot) * 3.0 * (1.0 - fogBank * 0.8);
    sky += vec3(0.62, 0.72, 1.0) * pow(max(moonDot, 0.0), 11.0) * 0.10;

    // ---- the night sky and the play, hanging in the fog above the trees ---
    {
        // Square coordinates: both axes in units of kMotifUnit radians.
        const float across = azimuth * 2.0 * PI / kMotifUnit;
        const float band = (height - 0.105) / kMotifUnit;
        const float fade =
            smoothstep(0.025, 0.125, height) * (1.0 - smoothstep(0.34, 0.66, height));

        if (fade > 0.002) {
            const vec2 pm = vec2(across, band);

            // The stars are the same night throughout, so they never crossfade.
            float lights = starField(pm, uTime) * 0.55;
            const vec2 starLocal =
                vec2((fract(pm.x / kStarStride) - 0.5) * kStarStride, pm.y);
            lights = max(lights, bethlehemStar(starLocal, vec2(0.08, 0.50), 0.085, uTime) * 1.25);

            // The scene changes by fading out and fading back in, with a breath
            // of plain fog in between.
            const float t = uBackdropMix;
            const float outAmt = 1.0 - smoothstep(0.0, 0.42, t);
            const float inAmt = smoothstep(0.58, 1.0, t);
            float actors = 0.0;  // "cast" is a reserved word in GLSL
            if (outAmt > 0.004) actors += players(uBackdropFrom, pm, uTime) * outAmt;
            if (inAmt > 0.004) actors += players(uBackdropTo, pm, uTime) * inAmt;
            actors = clamp(actors, 0.0, 1.0);

            // Players are shapes in the fog; the stars are light in it.
            sky += (fogColor * 0.75 + vec3(0.016, 0.019, 0.025)) * actors * fade;
            sky += (fogColor * 1.5 + vec3(0.10, 0.11, 0.13)) * lights * fade * uStarIntensity;
        }
    }

    // ---- the forest itself, in front of all of it -------------------------
    // Four belts of firs. Index 0 is the near edge of the wood: tallest in the
    // frame, fewest trees across it. Each belt behind stands lower and packs in
    // more trees, which is what distance does to a treeline.
    const float belts[4] = float[4](0.058, 0.044, 0.033, 0.024);
    const float densities[4] = float[4](34.0, 56.0, 92.0, 150.0);
    const float seeds[4] = float[4](1.0, 2.0, 3.0, 4.0);
    for (int i = 3; i >= 0; --i) {
        const float depth = float(i) / 3.0;
        const float top = pineSkyline(azimuth, densities[i], belts[i], seeds[i]) - 0.004;
        const float soft = mix(0.0035, 0.016, depth);
        const float cover = smoothstep(soft, -soft, height - top);
        if (cover <= 0.0) continue;

        // Within a belt the trunks drown in ground fog while the tips stay
        // readable, which is most of what makes a treeline look distant.
        const float intoFog = smoothstep(top, -0.02, height);
        vec3 treeColor = mix(vec3(0.022, 0.034, 0.052), fogColor * 0.80, depth * 0.72);
        treeColor = mix(treeColor, fogColor * 0.88, intoFog * mix(0.40, 0.75, depth));
        // Snow lying along the branches catches what light there is, so the
        // upper edge of every tree is brighter than its body.
        const float snow = smoothstep(mix(0.007, 0.013, depth), 0.0, top - height);
        treeColor = mix(treeColor, fogColor * 1.30 + vec3(0.014, 0.017, 0.023),
                        snow * mix(0.50, 0.26, depth));
        sky = mix(sky, treeColor, cover * mix(0.92, 0.42, depth));
    }

    // Below the treeline everything drowns in ground fog, which is also what
    // the snow field fades into, so the two meet without a seam.
    sky = mix(sky, fogColor * 0.96, smoothstep(0.0, -0.09, height));

    oColor = vec4(sky, 1.0);
}

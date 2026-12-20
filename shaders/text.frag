#version 460 core
// Lyrics drifting up the right of the frame, with the falling snow settling on
// top of the letters as they age. Each column of a line carries its own load,
// and once that load gets too heavy it slides off and drops away towards the
// line below.

#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 oColor;

uniform sampler2D uText;
uniform float uOpacity;
uniform float uSnow;     // 0 = just arrived, 1 = thoroughly covered
uniform float uAspect;   // width / height of the bitmap, to keep things square
uniform float uPad;      // transparent margin, as a fraction of the height
uniform float uVScale;   // how far past the bitmap the quad extends
uniform float uTime;
uniform vec2  uTexel;

const vec2 kRing[8] = vec2[8](vec2( 1, 0), vec2(-1, 0), vec2(0,  1), vec2(0, -1),
                              vec2( 0.707,  0.707), vec2(-0.707,  0.707),
                              vec2( 0.707, -0.707), vec2(-0.707, -0.707));

float coverage(vec2 uv) { return texture(uText, uv).a; }

float ringSample(float radius) {
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) sum += coverage(vUV + kRing[i] * uTexel * radius);
    return sum * 0.125;
}

float valueNoise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

// Premultiplied "over".
void over(inout vec3 dstRgb, inout float dstA, vec3 srcRgb, float srcA) {
    dstRgb = dstRgb * (1.0 - srcA) + srcRgb * srcA;
    dstA = dstA * (1.0 - srcA) + srcA;
}

// How deep the snow lies at this point along the line, 0..1. Three octaves
// driven to the extremes: snow gathers into separate heaps with bare stretches
// between them, rather than an even rim along every stroke -- an even rim just
// reads as a heavier font, not as snow.
float pileDepth(float x) {
    float a = valueNoise2(vec2(x *  3.5,  3.0));   // where the heaps sit
    float b = valueNoise2(vec2(x * 11.0,  8.0));   // their shape
    float c = valueNoise2(vec2(x * 29.0, 19.0));   // grain along the top edge
    float p = a * 0.58 + b * 0.29 + c * 0.13;
    p = smoothstep(0.26, 0.80, p);
    return p * p;   // squared, so the bare stretches stay bare
}

// Is there a stroke within `thickness` texels directly below this point? That
// is what the snow would be resting on. Texture rows run top-down, so "below
// on screen" means a larger v.
float strokeBelow(vec2 uv, float thickness) {
    // Evenly spaced steps miss thin diagonal strokes between two taps, and the
    // deeper heaps come out combed into stripes -- plain at the size the
    // closing card is drawn. Offsetting the whole set per pixel turns that
    // pattern into grain, which is what snow should look like anyway, and
    // costs one hash rather than the extra taps it would take to outrun it.
    const int kSteps = 6;
    float jitter = hash12(uv * 977.0);
    float support = 0.0;
    for (int i = 0; i < kSteps; ++i) {
        float f = (float(i) + jitter) / float(kSteps);
        support = max(support, coverage(uv + vec2(0.0, uTexel.y * thickness * f)));
    }
    return support;
}

// How deep the snow can lie, in bitmap texels, when a heap is at its
// fullest. The strokes of the face are around fourteen texels across, and a
// heap deeper than that bridges the counters of letters like 0 and 6 --
// strokeBelow finds the bottom of the enclosed space and fills it in, which
// turns the lettering into speckled mush rather than snow lying on top of it.
const float kDepthTexels = 22.0;

// The snow lying on top of the strokes at `uv`, as a mask.
float settled(vec2 uv, float thickness) {
    if (uv.y < 0.0 || uv.y > 1.0) return 0.0;
    return clamp(strokeBelow(uv, thickness) - coverage(uv), 0.0, 1.0);
}

void main() {
    // ---- which column of the line is this, and has it shed yet? -----------
    // Each column carries its own load and sheds at its own threshold, so the
    // pile is never level and a line never sheds all at once. All cheap, and
    // needed before the early-out below.
    const float columns = uAspect * 7.0;
    const float col = floor(vUV.x * columns);
    const vec3 r = hash33(vec3(col, 7.0, 1.0));
    const float shedAt = 0.38 + 0.42 * r.x;
    const float shed = smoothstep(shedAt, shedAt + 0.07, uSnow);

    // ---- where the snow that has let go would be, if any has --------------
    // Just the geometry for now. Most of this quad is the empty space below
    // the line, and working out how deep the snow lies costs three noise
    // lookups, so nothing reaches for those until it is clear this pixel can
    // show something.
    // Clock-driven, not load-driven: tying the fall to the load meant it
    // stopped dead once the load stopped growing, and hung between the lines.
    const float period = 3.2 + r.x * 2.6;              // seconds between sheds
    const float phase = uTime / period + r.y;
    const float fall = fract(phase);                   // always moving
    const float cycle = floor(phase);                  // which shed this is
    const float drop = fall * fall * (uVScale + 0.45); // accelerating
    const float drift = (r.z - 0.5) * 0.05 * fall;     // a little sideways
    // It is the pile itself, sampled further up the quad: what falls
    // therefore has the shape of what was sitting on the letter, and it leaves
    // from the letter. Spawning a blob at a fixed height instead made the snow
    // appear out of the air above the words and only then fall.
    const vec2 src = vec2(vUV.x - drift, vUV.y - drop);
    const bool mayFall = shed > 0.001 && src.y >= 0.0 && src.y <= 1.0;

    // Below the glyph bitmap there is nothing to draw but falling snow.
    const bool tail = vUV.y > 1.0;
    if (tail && !mayFall) discard;

    // How deep the snow would lie here with nothing having fallen off yet,
    // and how much of that leaves on each shed.
    const float full = uSnow * (0.04 + 1.20 * pileDepth(vUV.x * uAspect));
    const float released = full * 0.78 * shed;

    float falling = 0.0;
    if (mayFall && released > 0.003) {
        // The heap flattens as it goes, which helps it stop reading as a
        // solid piece of anything.
        falling = settled(src, released * kDepthTexels * (1.0 - 0.55 * fall));
        if (falling > 0.0) {
            // Taken straight, the falling mask carries the shape of the stroke
            // it was lying on, and what drops past the line below is legibly a
            // piece of a letter. So it comes apart at once: whole only for the
            // instant it parts from the glyph, then bitten into specks too
            // small to spell anything. Two octaves so they are not all of a
            // size, and both kept coarse enough to survive being resolved --
            // an octave at about a cell per pixel averages to grey and the
            // snow simply disappears.
            // Sampled against `src`, which travels with the snow, so the
            // speckle stays put on the piece that is falling. Sampling in
            // screen space and sliding the pattern by `fall` instead made the
            // texture crawl upwards over a mass that was moving down, and
            // close to the letter -- where the piece has barely moved yet --
            // that is all you see: the snow appearing to climb off the letter
            // before it drops. The cycle number keeps consecutive sheds from
            // crumbling identically.
            vec2 grainAt = vec2(src.x * uAspect, src.y) + vec2(cycle * 7.3, cycle * 3.1);
            float coarse = valueNoise2(grainAt * 26.0);
            float fine = valueNoise2(grainAt * 52.0 + 11.0);
            float crumble = coarse * 0.38 + fine * 0.62;
            // Intact for the first fifth of the drop and no longer.
            float intact = 1.0 - smoothstep(0.0, 0.20, fall);
            falling *= smoothstep(0.40, 0.74, crumble + intact);
            // It thins on the way down, and is gone by the time it reaches the
            // line below rather than stopping dead there.
            falling *= shed * (1.0 - 0.55 * fall);
            falling *= smoothstep(uVScale + 0.12, uVScale - 0.40, vUV.y);
        }
    }

    // Finishing here skips the glyph shading -- the outline ring and the
    // letters themselves -- for every pixel below the bitmap.
    if (tail) {
        const float tailA = falling * 0.90 * uOpacity;
        if (tailA < 0.002) discard;
        oColor = vec4(vec3(1.0) * tailA, tailA);
        return;
    }

    // ---- snow piling on the upper edges of the strokes --------------------
    const float core = coverage(vUV);
    // What is left after the shed columns have dropped their load.
    // The pile loses exactly what has just fallen, then builds back up
    // before the next shed. Holding it at a constant thin value instead left
    // a much thicker clump reappearing on top of it every time the fall
    // cycled round, which read as the snow jumping back up the letter before
    // dropping again.
    const float regrow = smoothstep(0.02, 0.80, fall);
    const float load = full - released * (1.0 - regrow);
    float cap = settled(vUV, load * kDepthTexels);
    cap *= smoothstep(0.0, 0.10, load);

    // ---- composite --------------------------------------------------------
    // A dark edge keeps the words legible over snow as well as over sky.
    const float outline = clamp(ringSample(3.2) * 2.0, 0.0, 1.0);

    vec3 rgb = vec3(0.0);
    float a = 0.0;
    over(rgb, a, vec3(0.015, 0.025, 0.050), outline * 0.60);
    over(rgb, a, vec3(0.95, 0.955, 0.98), core);
    // Settled snow reads colder and brighter than the letters it sits on.
    over(rgb, a, vec3(1.0, 1.0, 1.0), cap * 0.95);
    over(rgb, a, vec3(1.0, 1.0, 1.0), falling * 0.90 * (1.0 - core));

    a *= uOpacity;
    if (a < 0.002) discard;
    oColor = vec4(rgb * a, a);
}

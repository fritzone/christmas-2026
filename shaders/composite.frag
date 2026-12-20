#version 460 core
// Final pass: bloom blend, exposure, ACES tone map, vignette, grain, dither.

#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 oColor;

uniform sampler2D uHdr;
uniform sampler2D uBloom;
uniform float uExposure;
uniform float uBloomStrength;
uniform float uVignette;
uniform float uGrain;
// 0 while the show is playing; raised at the end to throw the scene out of
// focus and let it sink back, so the closing card has the frame to itself.
uniform float uDefocus;
uniform float uTime;
uniform vec2  uScreenSize;

// A disc of samples on the golden angle: an even spread for the number of
// taps, with no axis alignment to give the blur a direction.
vec3 defocused(vec2 uv, float radius) {
    const int kTaps = 24;
    const float kGolden = 2.39996323;
    vec3 sum = texture(uHdr, uv).rgb;
    float weight = 1.0;
    for (int i = 0; i < kTaps; ++i) {
        float a = float(i) * kGolden;
        // sqrt keeps the samples uniform over the disc rather than crowding
        // the middle, which would leave the blur looking undersampled.
        float r = sqrt((float(i) + 0.5) / float(kTaps)) * radius;
        vec2 o = vec2(cos(a), sin(a)) * r;
        o.y *= uScreenSize.x / uScreenSize.y;
        sum += texture(uHdr, uv + o).rgb;
        weight += 1.0;
    }
    return sum / weight;
}

void main() {
    vec3 hdr;
    if (uDefocus > 0.002) {
        // Blurring in HDR, before the tone map, is what makes the lights bloom
        // into rounded highlights instead of grey smears.
        hdr = defocused(vUV, uDefocus * 0.013);
    } else {
        hdr = texture(uHdr, vUV).rgb;
    }
    vec3 bloom = texture(uBloom, vUV).rgb;

    vec3 color = hdr + bloom * uBloomStrength;
    color *= uExposure;
    // Let the scene sink back as it softens, so white letters stay legible
    // over the lit snow.
    color *= mix(1.0, 0.42, uDefocus);

    // Subtle radial falloff; keeps the eye on the tree.
    vec2 centered = vUV - 0.5;
    centered.x *= uScreenSize.x / uScreenSize.y;
    float vig = 1.0 - uVignette * dot(centered, centered) * 1.35;
    color *= clamp(vig, 0.0, 1.0);

    color = acesFilmic(color);
    color = linearToSrgb(color);

    // Film grain, stronger in the shadows where banding would show.
    float grain = (hash12(vUV * uScreenSize + fract(uTime) * 1733.0) - 0.5);
    color += grain * uGrain * (1.0 - luminance(color) * 0.7);

    // Ordered dither to kill 8-bit banding in the sky gradient.
    float dither = (hash12(floor(vUV * uScreenSize)) - 0.5) / 255.0;
    oColor = vec4(max(color + dither, vec3(0.0)), 1.0);
}

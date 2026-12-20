#version 460 core
// 13-tap downsample (Jimenez / Call of Duty), with an optional soft-knee
// prefilter on the first level so only genuinely bright pixels bloom.

#include "common.glsl"

in vec2 vUV;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;
uniform vec2  uTexelSize;   // of the SOURCE texture
uniform int   uPrefilter;
uniform float uThreshold;
uniform float uSoftKnee;

vec3 prefilter(vec3 c) {
    float br = max(max(c.r, c.g), c.b);
    float knee = uThreshold * uSoftKnee + 1e-5;
    float soft = clamp(br - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee);
    float contribution = max(soft, br - uThreshold) / max(br, 1e-5);
    return c * contribution;
}

void main() {
    vec2 t = uTexelSize;

    vec3 a = texture(uSource, vUV + vec2(-2.0, 2.0) * t).rgb;
    vec3 b = texture(uSource, vUV + vec2( 0.0, 2.0) * t).rgb;
    vec3 c = texture(uSource, vUV + vec2( 2.0, 2.0) * t).rgb;
    vec3 d = texture(uSource, vUV + vec2(-2.0, 0.0) * t).rgb;
    vec3 e = texture(uSource, vUV).rgb;
    vec3 f = texture(uSource, vUV + vec2( 2.0, 0.0) * t).rgb;
    vec3 g = texture(uSource, vUV + vec2(-2.0,-2.0) * t).rgb;
    vec3 h = texture(uSource, vUV + vec2( 0.0,-2.0) * t).rgb;
    vec3 i = texture(uSource, vUV + vec2( 2.0,-2.0) * t).rgb;
    vec3 j = texture(uSource, vUV + vec2(-1.0, 1.0) * t).rgb;
    vec3 k = texture(uSource, vUV + vec2( 1.0, 1.0) * t).rgb;
    vec3 l = texture(uSource, vUV + vec2(-1.0,-1.0) * t).rgb;
    vec3 m = texture(uSource, vUV + vec2( 1.0,-1.0) * t).rgb;

    vec3 result = e * 0.125;
    result += (a + c + g + i) * 0.03125;
    result += (b + d + f + h) * 0.0625;
    result += (j + k + l + m) * 0.125;

    if (uPrefilter != 0) result = prefilter(result);
    oColor = vec4(result, 1.0);
}

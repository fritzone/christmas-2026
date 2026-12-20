#version 460 core
// 9-tap tent upsample, blended additively into the next larger mip.

in vec2 vUV;
layout(location = 0) out vec4 oColor;

uniform sampler2D uSource;
uniform vec2  uTexelSize;  // of the SOURCE texture
uniform float uRadius;

void main() {
    vec2 t = uTexelSize * uRadius;

    vec3 sum = texture(uSource, vUV + vec2(-1, -1) * t).rgb * 1.0;
    sum += texture(uSource, vUV + vec2(0, -1) * t).rgb * 2.0;
    sum += texture(uSource, vUV + vec2(1, -1) * t).rgb * 1.0;
    sum += texture(uSource, vUV + vec2(-1, 0) * t).rgb * 2.0;
    sum += texture(uSource, vUV).rgb * 4.0;
    sum += texture(uSource, vUV + vec2(1, 0) * t).rgb * 2.0;
    sum += texture(uSource, vUV + vec2(-1, 1) * t).rgb * 1.0;
    sum += texture(uSource, vUV + vec2(0, 1) * t).rgb * 2.0;
    sum += texture(uSource, vUV + vec2(1, 1) * t).rgb * 1.0;

    oColor = vec4(sum * (1.0 / 16.0), 1.0);
}

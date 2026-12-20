#version 460 core
// Flakes pick up the colour of nearby fairy lights through the same cluster
// grid the surfaces use, which is what sells the falling snow at night.

#include "common.glsl"
#include "lighting.glsl"

in vec2  vLocal;
in vec3  vWorldPos;
in float vViewDepth;
in float vFade;

layout(location = 0) out vec4 oColor;

uniform vec3  uCameraPos;
uniform vec3  uSkyColor;
uniform vec3  uMoonDir;
uniform vec3  uMoonColor;

void main() {
    float r = length(vLocal);
    if (r > 1.0) discard;
    // Soft round flake with a brighter core.
    float alpha = pow(1.0 - r, 1.6) * vFade;
    if (alpha < 0.004) discard;

    vec3 n = normalize(uCameraPos - vWorldPos);
    vec3 albedo = vec3(0.9);

    vec3 color = uSkyColor * albedo * 1.3;
    color += uMoonColor * albedo * INV_PI * max(dot(n, uMoonDir) * 0.5 + 0.5, 0.0);
    color += accumulatePointLights(vWorldPos, vViewDepth, gl_FragCoord.xy, n, n, albedo, 0.0, 0.85,
                                   0.0);

    oColor = vec4(color, alpha * 0.85);
}

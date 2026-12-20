#version 460 core
// Camera-facing billboards pulled straight out of the particle SSBO: no vertex
// buffer and no CPU readback involved.

#include "common.glsl"

struct Flake {
    vec4 positionSize;
    vec4 velocityPhase;
};

layout(std430, binding = 3) readonly buffer SnowBuffer { Flake flakes[]; };

uniform mat4 uView;
uniform mat4 uProj;
uniform vec3 uCamRight;
uniform vec3 uCamUp;

out vec2  vLocal;
out vec3  vWorldPos;
out float vViewDepth;
out float vFade;

const vec2 kCorners[6] = vec2[6](vec2(-1, -1), vec2(1, -1), vec2(1, 1),
                                 vec2(-1, -1), vec2(1, 1),  vec2(-1, 1));

void main() {
    vec2 corner = kCorners[gl_VertexID];
    vec4 ps = flakes[gl_InstanceID].positionSize;

    vec3 world = ps.xyz + (uCamRight * corner.x + uCamUp * corner.y) * ps.w;
    vec4 viewPos = uView * vec4(world, 1.0);

    vLocal = corner;
    vWorldPos = world;
    vViewDepth = -viewPos.z;
    // Fade flakes that are almost in the lens, and the ones far out in the fog.
    vFade = smoothstep(0.35, 1.6, vViewDepth) * (1.0 - smoothstep(22.0, 38.0, vViewDepth));

    gl_Position = uProj * viewPos;
}

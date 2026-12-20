#version 460 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
// Per-instance: the affine transform packed as three rows, plus the material.
layout(location = 3) in vec4 iRow0;
layout(location = 4) in vec4 iRow1;
layout(location = 5) in vec4 iRow2;
layout(location = 6) in vec4 iAlbedoMetallic;
layout(location = 7) in vec4 iEmissiveRoughness;

uniform mat4 uView;
uniform mat4 uProj;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec3 vAlbedo;
out vec3 vEmissive;
out float vMetallic;
out float vRoughness;
out float vViewDepth;

void main() {
    mat4 model = mat4(vec4(iRow0.x, iRow1.x, iRow2.x, 0.0),
                      vec4(iRow0.y, iRow1.y, iRow2.y, 0.0),
                      vec4(iRow0.z, iRow1.z, iRow2.z, 0.0),
                      vec4(iRow0.w, iRow1.w, iRow2.w, 1.0));

    vec4 world = model * vec4(aPosition, 1.0);
    // Needles and ribbons are scaled non-uniformly, so the normals need the
    // inverse transpose rather than the plain rotation.
    mat3 normalMatrix = transpose(inverse(mat3(model)));

    vWorldPos = world.xyz;
    vNormal = normalize(normalMatrix * aNormal);
    vUV = aUV;
    vAlbedo = iAlbedoMetallic.rgb;
    vMetallic = iAlbedoMetallic.a;
    vEmissive = iEmissiveRoughness.rgb;
    vRoughness = clamp(iEmissiveRoughness.a, 0.03, 1.0);

    vec4 viewPos = uView * world;
    vViewDepth = -viewPos.z;
    gl_Position = uProj * viewPos;
}

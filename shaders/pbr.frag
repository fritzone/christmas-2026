#version 460 core

#include "common.glsl"
#include "lighting.glsl"

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vAlbedo;
in vec3 vEmissive;
in float vMetallic;
in float vRoughness;
in float vViewDepth;

layout(location = 0) out vec4 oColor;

uniform vec3  uCameraPos;
uniform vec3  uMoonDir;        // points from the surface toward the moon
uniform vec3  uMoonColor;      // already multiplied by intensity
uniform vec3  uSkyColor;       // ambient from above
uniform vec3  uGroundColor;    // bounce from the snow
uniform float uFogDensity;
uniform vec3  uFogColor;
uniform float uTime;

uniform mat4      uShadowMatrix;
uniform sampler2D uShadowMap;
uniform float     uShadowTexel;
uniform int       uShadowEnabled;

// Which kind of surface this draw call is, so one shader can give each material
// the detail it needs without a texture in sight.
uniform int uSurface;
#define SURFACE_DEFAULT  0
#define SURFACE_SNOW     1
#define SURFACE_BARK     2
#define SURFACE_NEEDLE   3
#define SURFACE_ORNAMENT 4

// Rotated 8-tap Poisson disc: cheaper than a 5x5 box for similar softness.
const vec2 kPoisson[8] = vec2[8](
    vec2(-0.7071, 0.7071), vec2(0.0, -0.8750), vec2(0.5303, 0.5303), vec2(-0.6250, -0.1250),
    vec2(0.3536, -0.3536), vec2(0.8750, 0.0),  vec2(-0.1250, 0.6250), vec2(0.1250, -0.0625));

float sampleShadow(vec3 worldPos, float nDotL) {
    if (uShadowEnabled == 0) return 1.0;
    vec4 lightSpace = uShadowMatrix * vec4(worldPos, 1.0);
    vec3 proj = lightSpace.xyz / lightSpace.w;
    proj = proj * 0.5 + 0.5;
    if (proj.z > 1.0 || any(lessThan(proj.xy, vec2(0.0))) || any(greaterThan(proj.xy, vec2(1.0)))) {
        return 1.0;
    }
    // Slope-scaled bias keeps the needles from shadow-acneing themselves.
    float bias = clamp(0.0012 * tan(acos(clamp(nDotL, 0.0, 1.0))), 0.0004, 0.006);

    float angle = hash12(gl_FragCoord.xy) * 6.2831853;
    vec2 rot = vec2(cos(angle), sin(angle));
    float sum = 0.0;
    for (int i = 0; i < 8; ++i) {
        vec2 offset = vec2(kPoisson[i].x * rot.x - kPoisson[i].y * rot.y,
                           kPoisson[i].x * rot.y + kPoisson[i].y * rot.x);
        float depth = texture(uShadowMap, proj.xy + offset * uShadowTexel * 1.4).r;
        sum += (proj.z - bias) <= depth ? 1.0 : 0.0;
    }
    return sum * 0.125;
}

// Bump mapping without precomputed tangents: rebuild the surface frame from the
// screen-space derivatives of the world position (Mikkelsen's method).
vec3 perturbNormal(vec3 n, vec3 worldPos, float height, float strength) {
    vec3 dpx = dFdx(worldPos);
    vec3 dpy = dFdy(worldPos);
    float dhx = dFdx(height);
    float dhy = dFdy(height);
    vec3 r1 = cross(dpy, n);
    vec3 r2 = cross(n, dpx);
    float det = dot(dpx, r1);
    if (abs(det) < 1e-12) return n;
    vec3 grad = (r1 * dhx + r2 * dhy) / det;
    return normalize(n - strength * grad);
}

void main() {
    vec3 geoNormal = normalize(vNormal);
    vec3 v = normalize(uCameraPos - vWorldPos);
    vec3 n = geoNormal;
    // Thin geometry (needles, ribbons) can face away from the camera; flip so
    // both sides shade sensibly instead of going black.
    if (dot(n, v) < 0.0) n = -n;

    vec3 albedo = vAlbedo;
    float roughness = vRoughness;
    float metallic = vMetallic;
    float translucency = 0.0;

    if (uSurface == SURFACE_SNOW) {
        // Procedural glitter so the snow is not a flat white sheet.
        float grain = valueNoise3(vWorldPos * 9.0);
        albedo *= 0.88 + 0.12 * grain;
        float spark = pow(valueNoise3(vWorldPos * 140.0), 18.0);
        roughness = mix(roughness, 0.08, spark);
        metallic = mix(metallic, 0.4, spark);

    } else if (uSurface == SURFACE_BARK) {
        // Ridges running along the branch, from the tube UV: u wraps around,
        // v runs lengthwise. Without this the trunk is a smooth plastic pipe.
        float coarse = valueNoise3(vec3(vUV.x * 13.0, vUV.y * 0.85, 0.0));
        float fine = valueNoise3(vec3(vUV.x * 22.0, vUV.y * 2.40, 11.0));
        float cracks = valueNoise3(vec3(vUV.x * 7.0, vUV.y * 0.35, 23.0));
        float ridges = coarse * 0.6 + fine * 0.25 + cracks * 0.15;
        albedo *= 0.62 + 0.72 * ridges;
        roughness = clamp(roughness + 0.25 * (ridges - 0.5), 0.55, 1.0);
        n = perturbNormal(n, vWorldPos, ridges, 0.035);

    } else if (uSurface == SURFACE_NEEDLE) {
        // Darker where it meets the twig, paler toward the tip.
        albedo *= mix(0.62, 1.22, vUV.y);
        // Whole clumps of a real tree differ in tone; one flat green is the
        // single biggest giveaway that foliage is fake.
        float clump = valueNoise3(vWorldPos * 1.7);
        float fleck = valueNoise3(vWorldPos * 7.0);
        albedo *= 0.78 + 0.44 * clump;
        albedo *= 0.92 + 0.16 * fleck;
        // Firs carry two pale stomatal bands on the underside of each needle.
        float underside = smoothstep(0.05, 0.75, -geoNormal.y);
        albedo = mix(albedo, albedo * 1.32 + vec3(0.012, 0.016, 0.013), underside * 0.50);
        // Waxy, and thin enough for light to pass straight through.
        roughness = clamp(roughness + 0.08 * (fleck - 0.5), 0.55, 1.0);
        translucency = 0.55;

    } else if (uSurface == SURFACE_ORNAMENT) {
        // Hand-blown glass is never perfectly even; a flawless sphere reads as
        // injection-moulded plastic.
        float mottle = valueNoise3(vWorldPos * 9.0);
        float swirl = valueNoise3(vWorldPos * 3.5);
        roughness = clamp(roughness + 0.08 * (mottle - 0.5) + 0.05 * (swirl - 0.5), 0.05, 1.0);
        albedo *= 0.93 + 0.14 * swirl;
        n = perturbNormal(n, vWorldPos, mottle, 0.0015);
    }

    vec3 color = vec3(0.0);

    // --- directional moonlight with PCF shadows ---
    float nDotLMoon = dot(n, uMoonDir);
    float shadow = sampleShadow(vWorldPos, max(nDotLMoon, 0.0));
    color += brdf(n, v, uMoonDir, albedo, metallic, roughness, uMoonColor * shadow, translucency);

    // --- all the fairy lights / candle flames, via the cluster grid ---
    color += accumulatePointLights(vWorldPos, vViewDepth, gl_FragCoord.xy, n, v, albedo, metallic,
                                   roughness, translucency);

    // --- cheap two-colour ambient standing in for an IBL probe ---
    float up = n.y * 0.5 + 0.5;
    vec3 ambientIrradiance = mix(uGroundColor, uSkyColor, up);
    vec3 f0 = mix(vec3(0.04), albedo, metallic);
    float nDotV = max(dot(n, v), 1e-4);
    vec3 fresnelAmbient = f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(1.0 - nDotV, 5.0);
    color += ambientIrradiance * albedo * (1.0 - metallic);
    color += ambientIrradiance * fresnelAmbient * (1.0 - roughness * 0.75);
    // Skylight passes through thin foliage as well as bouncing off it.
    color += ambientIrradiance * albedo * translucency * 0.35;

    // --- emissive (bulbs, flames, star) ---
    color += vEmissive;

    // --- distance fog: the snow field has to dissolve into the same fog the
    // sky draws, or its far edge shows up as a hard line ---
    float fogDepth = vViewDepth * uFogDensity;
    float fog = 1.0 - exp(-fogDepth * fogDepth);
    color = mix(color, uFogColor, clamp(fog, 0.0, 1.0));

    oColor = vec4(color, 1.0);
}

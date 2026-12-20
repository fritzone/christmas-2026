// Cook-Torrance GGX BRDF plus the clustered point-light lookup.
// Expects common.glsl to be included first.

struct Light {
    vec4 positionRadius;    // xyz = world position, w = influence radius
    vec4 colorIntensity;    // rgb = linear colour, a = intensity
};

layout(std430, binding = 0) readonly buffer LightBuffer { Light lights[]; };
layout(std430, binding = 1) readonly buffer ClusterCountBuffer { uint clusterCounts[]; };
layout(std430, binding = 2) readonly buffer ClusterIndexBuffer { uint clusterIndices[]; };

uniform int   uLightCount;
uniform int   uUseClusters;
uniform vec2  uScreenSize;
uniform float uClusterZNear;
uniform float uClusterZFar;

// ---- BRDF -------------------------------------------------------------------
float distributionGGX(float nDotH, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float d = nDotH * nDotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-7);
}

float geometrySmithGGX(float nDotV, float nDotL, float roughness) {
    // Schlick-GGX with the Disney k remap, height-correlated enough for this.
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    float gv = nDotV / (nDotV * (1.0 - k) + k);
    float gl = nDotL / (nDotL * (1.0 - k) + k);
    return gv * gl;
}

vec3 fresnelSchlick(float cosTheta, vec3 f0) {
    return f0 + (1.0 - f0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Evaluates one light. `radiance` already includes colour * intensity * falloff.
// `translucency` > 0 makes the surface behave like a thin leaf: light arriving
// from behind it scatters through instead of being blocked.
vec3 brdf(vec3 n, vec3 v, vec3 l, vec3 albedo, float metallic, float roughness, vec3 radiance,
          float translucency) {
    vec3 result = vec3(0.0);
    float nDotL = dot(n, l);

    if (nDotL > 0.0) {
        float nDotV = max(dot(n, v), 1e-4);
        vec3 h = normalize(v + l);
        float nDotH = max(dot(n, h), 0.0);
        float vDotH = max(dot(v, h), 0.0);

        vec3 f0 = mix(vec3(0.04), albedo, metallic);
        float ndf = distributionGGX(nDotH, roughness);
        float geo = geometrySmithGGX(nDotV, nDotL, roughness);
        vec3 fresnel = fresnelSchlick(vDotH, f0);

        vec3 specular = (ndf * geo * fresnel) / max(4.0 * nDotV * nDotL, 1e-5);
        vec3 kD = (vec3(1.0) - fresnel) * (1.0 - metallic);
        result = (kD * albedo * INV_PI + specular) * radiance * nDotL;
    }

    if (translucency > 0.0) {
        // A needle lit from behind glows: most of the scattering is forward,
        // with a softer wrap around the edges. Chlorophyll absorbs blue, so
        // what comes through is markedly yellower than what bounces off.
        float forward = pow(clamp(dot(v, -l), 0.0, 1.0), 3.0);
        float through = clamp(-nDotL, 0.0, 1.0) * 0.40 + forward * 0.85;
        vec3 transmitted = albedo * vec3(1.30, 1.15, 0.50);
        result += transmitted * radiance * translucency * through * INV_PI;
    }
    return result;
}

// Inverse-square falloff, windowed so a light cannot reach past its radius.
float pointFalloff(float dist, float radius) {
    float s = dist / max(radius, 1e-3);
    float s2 = s * s;
    float window = clamp(1.0 - s2 * s2, 0.0, 1.0);
    return (window * window) / (dist * dist + 0.075);
}

int clusterIndexFor(vec2 fragCoord, float viewDepth) {
    ivec2 tile = ivec2(fragCoord / uScreenSize * vec2(CLUSTER_X, CLUSTER_Y));
    tile = clamp(tile, ivec2(0), ivec2(CLUSTER_X - 1, CLUSTER_Y - 1));
    float logRatio = log(uClusterZFar / uClusterZNear);
    float slice = log(max(viewDepth, uClusterZNear) / uClusterZNear) / logRatio *
                  float(CLUSTER_Z);
    int z = clamp(int(slice), 0, CLUSTER_Z - 1);
    return (z * CLUSTER_Y + tile.y) * CLUSTER_X + tile.x;
}

// Accumulates every point light that can reach this fragment.
vec3 accumulatePointLights(vec3 worldPos, float viewDepth, vec2 fragCoord, vec3 n, vec3 v,
                           vec3 albedo, float metallic, float roughness, float translucency) {
    vec3 sum = vec3(0.0);
    if (uUseClusters != 0) {
        int cluster = clusterIndexFor(fragCoord, viewDepth);
        uint count = min(clusterCounts[cluster], uint(MAX_LIGHTS_PER_CLUSTER));
        uint base = uint(cluster) * uint(MAX_LIGHTS_PER_CLUSTER);
        for (uint i = 0u; i < count; ++i) {
            uint li = clusterIndices[base + i];
            vec3 toLight = lights[li].positionRadius.xyz - worldPos;
            float dist = length(toLight);
            float fall = pointFalloff(dist, lights[li].positionRadius.w);
            if (fall <= 0.0) continue;
            vec3 radiance = lights[li].colorIntensity.rgb * lights[li].colorIntensity.a * fall;
            sum += brdf(n, v, toLight / max(dist, 1e-5), albedo, metallic, roughness, radiance,
                        translucency);
        }
    } else {
        for (int i = 0; i < uLightCount; ++i) {
            vec3 toLight = lights[i].positionRadius.xyz - worldPos;
            float dist = length(toLight);
            float fall = pointFalloff(dist, lights[i].positionRadius.w);
            if (fall <= 0.0) continue;
            vec3 radiance = lights[i].colorIntensity.rgb * lights[i].colorIntensity.a * fall;
            sum += brdf(n, v, toLight / max(dist, 1e-5), albedo, metallic, roughness, radiance,
                        translucency);
        }
    }
    return sum;
}

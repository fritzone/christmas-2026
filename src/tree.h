// Seed-driven procedural generation of the whole scene: fir tree skeleton,
// needles, baubles, fairy lights, tinsel, star, pot, presents and snowy ground.
// The same seed always produces the same scene.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "math3d.h"
#include "mesh.h"

struct PointLight {
    m3::Vec3 position{0, 0, 0};
    float radius = 1.0f;       // influence radius, used for culling and falloff
    m3::Vec3 color{1, 1, 1};
    float intensity = 1.0f;
    float twinklePhase = 0.0f;
    float twinkleSpeed = 1.0f;
    float twinkleDepth = 0.35f;  // 0 = steady, 1 = blinks fully off
};

// Everything needed to animate one candle flame. Parallel to the first
// flames.size() entries of both `lights` and `bulbs.instances`.
struct FlameAnim {
    m3::Vec3 base{0, 0, 0};  // the wick; the flame leans about this point
    float radius = 0.02f;
    float height = 0.05f;
    float phase = 0.0f;      // so no two flames move alike
    float speed = 1.0f;
};

// A merged static mesh drawn with one material.
struct Prop {
    MeshData data;
    Material material;
};

// A prototype mesh drawn many times with per-instance transforms/materials.
struct InstancedProp {
    MeshData proto;
    std::vector<Instance> instances;
};

struct TreeScene {
    Prop bark;        // trunk + branches + twigs
    Prop wire;        // fairy-light cable
    Prop star;        // topper
    Prop pot;         // tree stand
    Prop ground;      // snowy terrain

    InstancedProp needles;
    InstancedProp baubles;   // + their caps
    InstancedProp bulbs;     // emissive light sources: bulbs, or candle flames
    InstancedProp candles;   // wax candle bodies (candlelit themes only)
    InstancedProp strawStars;// traditional straw stars
    InstancedProp gifts;     // present boxes, ribbons and bows

    std::vector<PointLight> lights;
    std::vector<FlameAnim> flames;  // empty unless the theme is candlelit

    m3::Vec3 starPosition{0, 1, 0};
    // Index into `lights` of the star's own light; kNoLight when there is none.
    static constexpr std::size_t kNoLight = static_cast<std::size_t>(-1);
    std::size_t starLightIndex = kNoLight;
    float height = 0.0f;
    float radius = 0.0f;
    std::uint64_t seed = 0;
    std::string themeName;

    std::size_t triangleCount() const;
};

// Hard ceiling shared with the clustered-lighting buffers.
constexpr int kMaxLights = 384;

// The decoration themes, for the --theme switch.
int themeCount();
const char* themeName(int index);
// Looks a theme up by name (case-insensitive, prefix match) or by index;
// returns -1 if nothing matches.
int findTheme(const std::string& nameOrIndex);

// `themeOverride` picks a specific theme; pass -1 to let the seed choose.
// `opulent` generates the fuller, more heavily dressed tree: denser foliage,
// more ornaments, a longer light string and more parcels underneath. It costs
// roughly twice the triangles of the plain tree.
TreeScene generateScene(std::uint64_t seed, int themeOverride = -1, bool opulent = true);

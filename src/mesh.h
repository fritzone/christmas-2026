// Vertex/instance buffers and the procedural geometry builders the scene is
// assembled from (tubes for the trunk and branches; spheres for baubles
// and bulbs; boxes for presents; an extruded star for the top).
#pragma once

#include <cstdint>
#include <vector>

#include "gl46.h"
#include "math3d.h"

struct Vertex {
    m3::Vec3 position;
    m3::Vec3 normal;
    m3::Vec2 uv;
};

// One instance of a mesh: an affine transform stored as three rows plus the
// material. 80 bytes, which keeps 100k+ needles comfortably small.
struct Instance {
    float row0[4] = {1, 0, 0, 0};
    float row1[4] = {0, 1, 0, 0};
    float row2[4] = {0, 0, 1, 0};
    float albedoMetallic[4] = {1, 1, 1, 0};
    float emissiveRoughness[4] = {0, 0, 0, 0.5f};
};

struct Material {
    m3::Vec3 albedo{0.8f, 0.8f, 0.8f};
    float metallic = 0.0f;
    float roughness = 0.5f;
    m3::Vec3 emissive{0, 0, 0};
};

Instance makeInstance(const m3::Mat4& model, const Material& mat);

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;

    std::uint32_t baseVertex() const { return static_cast<std::uint32_t>(vertices.size()); }
    void append(const MeshData& other, const m3::Mat4& xform);
    void clear() { vertices.clear(); indices.clear(); }
};

class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void create(const MeshData& data);
    void destroy();

    // Uploads per-instance data and wires up the instanced attributes.
    void setInstances(const std::vector<Instance>& instances);
    void updateInstances(const std::vector<Instance>& instances);  // same count, new contents

    void drawInstanced() const;
    void drawInstanced(GLsizei count) const;

    GLsizei indexCount() const { return indexCount_; }
    GLsizei instanceCount() const { return instanceCount_; }
    bool valid() const { return vao_ != 0; }

private:
    void ensureInstanceAttribs();

    GLuint vao_ = 0, vbo_ = 0, ebo_ = 0, ibo_ = 0;
    GLsizei indexCount_ = 0;
    GLsizei instanceCount_ = 0;
    GLsizeiptr instanceCapacity_ = 0;
};

// ----------------------------------------------------------- geometry ------
namespace geo {

struct PathPoint {
    m3::Vec3 position;
    float radius = 1.0f;
};

// Sweeps a circular cross-section along a poly-line using parallel-transport
// frames, so long curved branches do not twist.
void addTube(MeshData& out, const std::vector<PathPoint>& path, int radialSegments, bool capStart,
             bool capEnd, float vScale = 1.0f);

void addSphere(MeshData& out, const m3::Mat4& xform, float radius, int slices, int stacks);
void addBox(MeshData& out, const m3::Mat4& xform, const m3::Vec3& halfExtents);
// A flat grid on the XZ plane; `displace` can lift vertices for snow drifts.
void addGrid(MeshData& out, float halfSize, int divisions, float (*displace)(float, float));
// Extruded n-pointed star in the XY plane, facing +Z.
void addStar(MeshData& out, const m3::Mat4& xform, int points, float outerRadius,
             float innerRadius, float thickness);
// A single conifer needle: a slim 3-sided spike along +Y, unit length.
void addNeedle(MeshData& out);
// A candle flame: a teardrop of revolution along +Y, unit height and unit
// maximum radius, so an instance transform can scale it freely.
void addFlame(MeshData& out, int segments, int rings);
}  // namespace geo

#include "mesh.h"

#include <cstring>

using namespace m3;

Instance makeInstance(const Mat4& model, const Material& mat) {
    Instance inst;
    // Store the affine transform row-wise: three vec4 attributes instead of a
    // full mat4, which the vertex shader re-assembles.
    for (int c = 0; c < 4; ++c) {
        inst.row0[c] = model.at(c, 0);
        inst.row1[c] = model.at(c, 1);
        inst.row2[c] = model.at(c, 2);
    }
    inst.albedoMetallic[0] = mat.albedo.x;
    inst.albedoMetallic[1] = mat.albedo.y;
    inst.albedoMetallic[2] = mat.albedo.z;
    inst.albedoMetallic[3] = mat.metallic;
    inst.emissiveRoughness[0] = mat.emissive.x;
    inst.emissiveRoughness[1] = mat.emissive.y;
    inst.emissiveRoughness[2] = mat.emissive.z;
    inst.emissiveRoughness[3] = mat.roughness;
    return inst;
}

void MeshData::append(const MeshData& other, const Mat4& xform) {
    const std::uint32_t base = baseVertex();
    float nrm[9];
    normalMatrix3(xform, nrm);

    vertices.reserve(vertices.size() + other.vertices.size());
    for (const Vertex& v : other.vertices) {
        Vertex o;
        o.position = transformPoint(xform, v.position);
        o.normal = normalize(Vec3{
            nrm[0] * v.normal.x + nrm[3] * v.normal.y + nrm[6] * v.normal.z,
            nrm[1] * v.normal.x + nrm[4] * v.normal.y + nrm[7] * v.normal.z,
            nrm[2] * v.normal.x + nrm[5] * v.normal.y + nrm[8] * v.normal.z});
        o.uv = v.uv;
        vertices.push_back(o);
    }
    indices.reserve(indices.size() + other.indices.size());
    for (std::uint32_t i : other.indices) indices.push_back(base + i);
}

// ------------------------------------------------------------------- Mesh ----
Mesh::~Mesh() { destroy(); }

void Mesh::destroy() {
    if (ibo_) { glDeleteBuffers(1, &ibo_); ibo_ = 0; }
    if (ebo_) { glDeleteBuffers(1, &ebo_); ebo_ = 0; }
    if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
    indexCount_ = 0;
    instanceCount_ = 0;
    instanceCapacity_ = 0;
}

void Mesh::create(const MeshData& data) {
    destroy();
    if (data.vertices.empty() || data.indices.empty()) return;

    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);

    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)),
                 data.vertices.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &ebo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(data.indices.size() * sizeof(std::uint32_t)),
                 data.indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, uv)));

    glBindVertexArray(0);
    indexCount_ = static_cast<GLsizei>(data.indices.size());
}

void Mesh::ensureInstanceAttribs() {
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, ibo_);
    for (int i = 0; i < 5; ++i) {
        const GLuint loc = 3u + static_cast<GLuint>(i);
        glEnableVertexAttribArray(loc);
        glVertexAttribPointer(loc, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
                              reinterpret_cast<void*>(static_cast<std::size_t>(i) * 4 * sizeof(float)));
        glVertexAttribDivisor(loc, 1);
    }
    glBindVertexArray(0);
}

void Mesh::setInstances(const std::vector<Instance>& instances) {
    if (!vao_) return;
    instanceCount_ = static_cast<GLsizei>(instances.size());
    if (instances.empty()) return;

    const GLsizeiptr bytes = static_cast<GLsizeiptr>(instances.size() * sizeof(Instance));
    if (!ibo_) glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ARRAY_BUFFER, bytes, instances.data(), GL_DYNAMIC_DRAW);
    instanceCapacity_ = bytes;
    ensureInstanceAttribs();
}

void Mesh::updateInstances(const std::vector<Instance>& instances) {
    if (!ibo_ || instances.empty()) { setInstances(instances); return; }
    const GLsizeiptr bytes = static_cast<GLsizeiptr>(instances.size() * sizeof(Instance));
    glBindBuffer(GL_ARRAY_BUFFER, ibo_);
    if (bytes > instanceCapacity_) {
        glBufferData(GL_ARRAY_BUFFER, bytes, instances.data(), GL_DYNAMIC_DRAW);
        instanceCapacity_ = bytes;
    } else {
        glBufferSubData(GL_ARRAY_BUFFER, 0, bytes, instances.data());
    }
    instanceCount_ = static_cast<GLsizei>(instances.size());
}

void Mesh::drawInstanced() const { drawInstanced(instanceCount_); }

void Mesh::drawInstanced(GLsizei count) const {
    if (!vao_ || indexCount_ == 0 || count <= 0) return;
    glBindVertexArray(vao_);
    glDrawElementsInstanced(GL_TRIANGLES, indexCount_, GL_UNSIGNED_INT, nullptr, count);
}

// --------------------------------------------------------------- geometry ----
namespace geo {

namespace {

void addFlatTriangle(MeshData& d, const Vec3& a, const Vec3& b, const Vec3& c, const Vec2& uva,
                     const Vec2& uvb, const Vec2& uvc) {
    Vec3 n = normalize(cross(b - a, c - a));
    const std::uint32_t base = d.baseVertex();
    d.vertices.push_back({a, n, uva});
    d.vertices.push_back({b, n, uvb});
    d.vertices.push_back({c, n, uvc});
    d.indices.push_back(base + 0);
    d.indices.push_back(base + 1);
    d.indices.push_back(base + 2);
}

void addFlatQuad(MeshData& d, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& dd) {
    addFlatTriangle(d, a, b, c, {0, 0}, {1, 0}, {1, 1});
    addFlatTriangle(d, a, c, dd, {0, 0}, {1, 1}, {0, 1});
}

}  // namespace

void addTube(MeshData& out, const std::vector<PathPoint>& path, int radialSegments, bool capStart,
             bool capEnd, float vScale) {
    const int n = static_cast<int>(path.size());
    if (n < 2 || radialSegments < 3) return;

    std::vector<Vec3> tangents(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        Vec3 prev = path[static_cast<std::size_t>(i > 0 ? i - 1 : 0)].position;
        Vec3 next = path[static_cast<std::size_t>(i < n - 1 ? i + 1 : n - 1)].position;
        Vec3 t = next - prev;
        if (lengthSq(t) < 1e-12f) t = Vec3{0, 1, 0};
        tangents[static_cast<std::size_t>(i)] = normalize(t);
    }

    const std::uint32_t base = out.baseVertex();
    Vec3 normalRef = perpendicular(tangents[0]);
    float v = 0.0f;

    for (int i = 0; i < n; ++i) {
        const Vec3 t = tangents[static_cast<std::size_t>(i)];
        if (i > 0) {
            // Parallel transport: rotate the reference frame by the minimal
            // rotation taking the previous tangent onto this one.
            const Vec3 tPrev = tangents[static_cast<std::size_t>(i - 1)];
            Vec3 axis = cross(tPrev, t);
            const float axisLen = length(axis);
            if (axisLen > 1e-6f) {
                axis = axis / axisLen;
                const float angle = std::atan2(axisLen, dot(tPrev, t));
                normalRef = transformDir(rotation(axis, angle), normalRef);
            }
            v += length(path[static_cast<std::size_t>(i)].position -
                        path[static_cast<std::size_t>(i - 1)].position) * vScale;
        }
        // Re-orthogonalise against drift.
        normalRef = normalize(normalRef - t * dot(normalRef, t));
        const Vec3 binormal = cross(t, normalRef);

        // Slope of the radius along the path tilts the surface normal.
        float dr = 0.0f;
        {
            const int i0 = i > 0 ? i - 1 : i;
            const int i1 = i < n - 1 ? i + 1 : i;
            const float ds = length(path[static_cast<std::size_t>(i1)].position -
                                    path[static_cast<std::size_t>(i0)].position);
            if (ds > 1e-6f) {
                dr = (path[static_cast<std::size_t>(i1)].radius -
                      path[static_cast<std::size_t>(i0)].radius) / ds;
            }
        }

        for (int j = 0; j <= radialSegments; ++j) {
            const float a = kTwoPi * static_cast<float>(j) / static_cast<float>(radialSegments);
            const Vec3 dir = normalRef * std::cos(a) + binormal * std::sin(a);
            Vertex vert;
            vert.position = path[static_cast<std::size_t>(i)].position +
                            dir * path[static_cast<std::size_t>(i)].radius;
            vert.normal = normalize(dir - t * dr);
            vert.uv = {static_cast<float>(j) / static_cast<float>(radialSegments), v};
            out.vertices.push_back(vert);
        }
    }

    const std::uint32_t ring = static_cast<std::uint32_t>(radialSegments + 1);
    for (int i = 0; i + 1 < n; ++i) {
        for (int j = 0; j < radialSegments; ++j) {
            const std::uint32_t a = base + static_cast<std::uint32_t>(i) * ring +
                                    static_cast<std::uint32_t>(j);
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + ring;
            const std::uint32_t d = c + 1;
            out.indices.push_back(a); out.indices.push_back(c); out.indices.push_back(b);
            out.indices.push_back(b); out.indices.push_back(c); out.indices.push_back(d);
        }
    }

    auto addCap = [&](int i, bool flip) {
        const Vec3 center = path[static_cast<std::size_t>(i)].position;
        const Vec3 nrm = flip ? -tangents[static_cast<std::size_t>(i)]
                              : tangents[static_cast<std::size_t>(i)];
        const std::uint32_t c = out.baseVertex();
        out.vertices.push_back({center, nrm, {0.5f, 0.5f}});
        for (int j = 0; j <= radialSegments; ++j) {
            const std::uint32_t src = base + static_cast<std::uint32_t>(i) * ring +
                                      static_cast<std::uint32_t>(j);
            Vertex vert = out.vertices[src];
            vert.normal = nrm;
            out.vertices.push_back(vert);
        }
        for (int j = 0; j < radialSegments; ++j) {
            const std::uint32_t a = c + 1 + static_cast<std::uint32_t>(j);
            const std::uint32_t b = a + 1;
            if (flip) { out.indices.push_back(c); out.indices.push_back(a); out.indices.push_back(b); }
            else      { out.indices.push_back(c); out.indices.push_back(b); out.indices.push_back(a); }
        }
    };
    if (capStart) addCap(0, true);
    if (capEnd) addCap(n - 1, false);
}

void addSphere(MeshData& out, const Mat4& xform, float radius, int slices, int stacks) {
    MeshData d;
    for (int i = 0; i <= stacks; ++i) {
        const float phi = kPi * static_cast<float>(i) / static_cast<float>(stacks);
        const float y = std::cos(phi), r = std::sin(phi);
        for (int j = 0; j <= slices; ++j) {
            const float theta = kTwoPi * static_cast<float>(j) / static_cast<float>(slices);
            const Vec3 n{r * std::cos(theta), y, r * std::sin(theta)};
            d.vertices.push_back({n * radius, n,
                                  {static_cast<float>(j) / static_cast<float>(slices),
                                   static_cast<float>(i) / static_cast<float>(stacks)}});
        }
    }
    const std::uint32_t ring = static_cast<std::uint32_t>(slices + 1);
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            const std::uint32_t a = static_cast<std::uint32_t>(i) * ring + static_cast<std::uint32_t>(j);
            const std::uint32_t b = a + 1, c = a + ring, e = c + 1;
            d.indices.push_back(a); d.indices.push_back(c); d.indices.push_back(b);
            d.indices.push_back(b); d.indices.push_back(c); d.indices.push_back(e);
        }
    }
    out.append(d, xform);
}

void addBox(MeshData& out, const Mat4& xform, const Vec3& h) {
    MeshData d;
    const Vec3 p[8] = {{-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, h.y, -h.z}, {-h.x, h.y, -h.z},
                       {-h.x, -h.y, h.z},  {h.x, -h.y, h.z},  {h.x, h.y, h.z},  {-h.x, h.y, h.z}};
    addFlatQuad(d, p[4], p[5], p[6], p[7]);  // +Z
    addFlatQuad(d, p[1], p[0], p[3], p[2]);  // -Z
    addFlatQuad(d, p[5], p[1], p[2], p[6]);  // +X
    addFlatQuad(d, p[0], p[4], p[7], p[3]);  // -X
    addFlatQuad(d, p[3], p[7], p[6], p[2]);  // +Y
    addFlatQuad(d, p[4], p[0], p[1], p[5]);  // -Y
    out.append(d, xform);
}

void addGrid(MeshData& out, float halfSize, int divisions, float (*displace)(float, float)) {
    MeshData d;
    const float step = 2.0f * halfSize / static_cast<float>(divisions);
    for (int i = 0; i <= divisions; ++i) {
        for (int j = 0; j <= divisions; ++j) {
            const float x = -halfSize + step * static_cast<float>(j);
            const float z = -halfSize + step * static_cast<float>(i);
            const float y = displace ? displace(x, z) : 0.0f;
            Vec3 n{0, 1, 0};
            if (displace) {
                const float e = step * 0.5f;
                const float dx = displace(x + e, z) - displace(x - e, z);
                const float dz = displace(x, z + e) - displace(x, z - e);
                n = normalize(Vec3{-dx, 2.0f * e, -dz});
            }
            d.vertices.push_back({{x, y, z}, n, {x * 0.25f, z * 0.25f}});
        }
    }
    const std::uint32_t ring = static_cast<std::uint32_t>(divisions + 1);
    for (int i = 0; i < divisions; ++i) {
        for (int j = 0; j < divisions; ++j) {
            const std::uint32_t a = static_cast<std::uint32_t>(i) * ring + static_cast<std::uint32_t>(j);
            const std::uint32_t b = a + 1, c = a + ring, e = c + 1;
            d.indices.push_back(a); d.indices.push_back(c); d.indices.push_back(b);
            d.indices.push_back(b); d.indices.push_back(c); d.indices.push_back(e);
        }
    }
    out.append(d, identity());
}

void addStar(MeshData& out, const Mat4& xform, int points, float outerRadius, float innerRadius,
             float thickness) {
    MeshData d;
    const int rim = points * 2;
    std::vector<Vec3> rimPts(static_cast<std::size_t>(rim));
    for (int i = 0; i < rim; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / static_cast<float>(rim) + kPi * 0.5f;
        const float r = (i % 2 == 0) ? outerRadius : innerRadius;
        rimPts[static_cast<std::size_t>(i)] = {std::cos(a) * r, std::sin(a) * r, 0.0f};
    }
    // Two shallow pyramids share the rim, giving the facets a real star glint.
    const Vec3 front{0, 0, thickness * 0.5f};
    const Vec3 back{0, 0, -thickness * 0.5f};
    for (int i = 0; i < rim; ++i) {
        const Vec3& a = rimPts[static_cast<std::size_t>(i)];
        const Vec3& b = rimPts[static_cast<std::size_t>((i + 1) % rim)];
        addFlatTriangle(d, front, a, b, {0.5f, 0.5f}, {0, 0}, {1, 0});
        addFlatTriangle(d, back, b, a, {0.5f, 0.5f}, {1, 0}, {0, 0});
    }
    out.append(d, xform);
}

void addFlame(MeshData& out, int segments, int rings) {
    std::vector<PathPoint> path;
    path.reserve(static_cast<std::size_t>(rings + 1));
    for (int i = 0; i <= rings; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rings);
        float r;
        if (t < 0.25f) {
            // Rounded shoulder where the flame swells above the wick.
            const float u = (0.25f - t) / 0.25f;
            r = std::sqrt(maxf(0.0f, 1.0f - u * u));
        } else {
            // Slightly concave taper up to the point.
            r = std::pow((1.0f - t) / 0.75f, 1.35f);
        }
        path.push_back({{0.0f, t, 0.0f}, maxf(r, 1e-4f)});
    }
    addTube(out, path, segments, false, false, 1.0f);
}

void addNeedle(MeshData& out) {
    MeshData d;
    const Vec3 tip{0, 1, 0};
    Vec3 b[3];
    for (int i = 0; i < 3; ++i) {
        const float a = kTwoPi * static_cast<float>(i) / 3.0f;
        b[i] = {std::cos(a), 0.0f, std::sin(a)};
    }
    for (int i = 0; i < 3; ++i) {
        addFlatTriangle(d, b[i], b[(i + 1) % 3], tip, {0, 0}, {1, 0}, {0.5f, 1});
    }
    addFlatTriangle(d, b[2], b[1], b[0], {0, 0}, {1, 0}, {1, 1});
    out.append(d, identity());
}

}  // namespace geo

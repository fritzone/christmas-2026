// Small header-only linear algebra for the renderer. Column-major matrices so
// the storage can be handed straight to glUniformMatrix*fv without transposing.
#pragma once

#include <cmath>
#include <cstdint>

namespace m3 {

constexpr float kPi     = 3.14159265358979323846f;
constexpr float kTwoPi  = 6.28318530717958647692f;
constexpr float kDegToRad = kPi / 180.0f;

inline float radians(float deg) { return deg * kDegToRad; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float saturate(float v) { return clampf(v, 0.0f, 1.0f); }
inline float smoothstepf(float a, float b, float x) {
    float t = saturate((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float minf(float a, float b) { return a < b ? a : b; }
inline float maxf(float a, float b) { return a > b ? a : b; }

// ------------------------------------------------------------------ vectors --
struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float a, float b) : x(a), y(b) {}
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    explicit Vec3(float s) : x(s), y(s), z(s) {}
};

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    Vec4() = default;
    Vec4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
    Vec4(const Vec3& v, float d) : x(v.x), y(v.y), z(v.z), w(d) {}
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator-(const Vec3& a) { return {-a.x, -a.y, -a.z}; }
inline Vec3 operator*(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline Vec3 operator*(float s, const Vec3& a) { return a * s; }
inline Vec3 operator*(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline Vec3 operator/(const Vec3& a, float s) { return a * (1.0f / s); }
inline Vec3& operator+=(Vec3& a, const Vec3& b) { a = a + b; return a; }
inline Vec3& operator-=(Vec3& a, const Vec3& b) { a = a - b; return a; }
inline Vec3& operator*=(Vec3& a, float s) { a = a * s; return a; }

inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline float lengthSq(const Vec3& v) { return dot(v, v); }
inline Vec3 normalize(const Vec3& v) {
    float l = length(v);
    return l > 1e-20f ? v / l : Vec3{0, 1, 0};
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
// Any unit vector perpendicular to n, built branchlessly enough to be stable.
inline Vec3 perpendicular(const Vec3& n) {
    Vec3 a = std::fabs(n.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    return normalize(cross(n, a));
}

// ----------------------------------------------------------------- matrices --
struct Mat4 {
    // m[column * 4 + row]
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    float& at(int c, int r) { return m[c * 4 + r]; }
    float at(int c, int r) const { return m[c * 4 + r]; }
};

inline Mat4 identity() { return Mat4{}; }

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += a.at(k, row) * b.at(c, k);
            r.at(c, row) = s;
        }
    }
    return r;
}

inline Vec4 operator*(const Mat4& a, const Vec4& v) {
    Vec4 r;
    r.x = a.at(0, 0) * v.x + a.at(1, 0) * v.y + a.at(2, 0) * v.z + a.at(3, 0) * v.w;
    r.y = a.at(0, 1) * v.x + a.at(1, 1) * v.y + a.at(2, 1) * v.z + a.at(3, 1) * v.w;
    r.z = a.at(0, 2) * v.x + a.at(1, 2) * v.y + a.at(2, 2) * v.z + a.at(3, 2) * v.w;
    r.w = a.at(0, 3) * v.x + a.at(1, 3) * v.y + a.at(2, 3) * v.z + a.at(3, 3) * v.w;
    return r;
}

inline Vec3 transformPoint(const Mat4& a, const Vec3& p) {
    Vec4 r = a * Vec4{p, 1.0f};
    return {r.x, r.y, r.z};
}
inline Vec3 transformDir(const Mat4& a, const Vec3& p) {
    Vec4 r = a * Vec4{p, 0.0f};
    return {r.x, r.y, r.z};
}

inline Mat4 translation(const Vec3& t) {
    Mat4 r;
    r.at(3, 0) = t.x; r.at(3, 1) = t.y; r.at(3, 2) = t.z;
    return r;
}

inline Mat4 scaling(const Vec3& s) {
    Mat4 r;
    r.at(0, 0) = s.x; r.at(1, 1) = s.y; r.at(2, 2) = s.z;
    return r;
}

inline Mat4 rotation(const Vec3& axisIn, float angle) {
    Vec3 a = normalize(axisIn);
    float s = std::sin(angle), c = std::cos(angle), t = 1.0f - c;
    Mat4 r;
    r.at(0, 0) = t * a.x * a.x + c;
    r.at(0, 1) = t * a.x * a.y + s * a.z;
    r.at(0, 2) = t * a.x * a.z - s * a.y;
    r.at(1, 0) = t * a.x * a.y - s * a.z;
    r.at(1, 1) = t * a.y * a.y + c;
    r.at(1, 2) = t * a.y * a.z + s * a.x;
    r.at(2, 0) = t * a.x * a.z + s * a.y;
    r.at(2, 1) = t * a.y * a.z - s * a.x;
    r.at(2, 2) = t * a.z * a.z + c;
    return r;
}

// Orthonormal basis whose +Y axis points along dir: used to orient branches,
// needles and ornament hooks from a direction vector alone.
inline Mat4 basisAlignY(const Vec3& dirIn) {
    Vec3 up = normalize(dirIn);
    Vec3 right = normalize(cross(up, perpendicular(up)));
    Vec3 fwd = cross(right, up);
    Mat4 r;
    r.at(0, 0) = right.x; r.at(0, 1) = right.y; r.at(0, 2) = right.z;
    r.at(1, 0) = up.x;    r.at(1, 1) = up.y;    r.at(1, 2) = up.z;
    r.at(2, 0) = fwd.x;   r.at(2, 1) = fwd.y;   r.at(2, 2) = fwd.z;
    return r;
}

inline Mat4 perspective(float fovYRad, float aspect, float zNear, float zFar) {
    float f = 1.0f / std::tan(fovYRad * 0.5f);
    Mat4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = 0.0f;
    r.at(0, 0) = f / aspect;
    r.at(1, 1) = f;
    r.at(2, 2) = (zFar + zNear) / (zNear - zFar);
    r.at(2, 3) = -1.0f;
    r.at(3, 2) = (2.0f * zFar * zNear) / (zNear - zFar);
    return r;
}

inline Mat4 ortho(float l, float r_, float b, float t, float n, float f) {
    Mat4 r;
    r.at(0, 0) = 2.0f / (r_ - l);
    r.at(1, 1) = 2.0f / (t - b);
    r.at(2, 2) = -2.0f / (f - n);
    r.at(3, 0) = -(r_ + l) / (r_ - l);
    r.at(3, 1) = -(t + b) / (t - b);
    r.at(3, 2) = -(f + n) / (f - n);
    return r;
}

inline Mat4 lookAt(const Vec3& eye, const Vec3& center, const Vec3& upHint) {
    Vec3 f = normalize(center - eye);
    Vec3 s = normalize(cross(f, upHint));
    Vec3 u = cross(s, f);
    Mat4 r;
    r.at(0, 0) = s.x; r.at(1, 0) = s.y; r.at(2, 0) = s.z;
    r.at(0, 1) = u.x; r.at(1, 1) = u.y; r.at(2, 1) = u.z;
    r.at(0, 2) = -f.x; r.at(1, 2) = -f.y; r.at(2, 2) = -f.z;
    r.at(3, 0) = -dot(s, eye);
    r.at(3, 1) = -dot(u, eye);
    r.at(3, 2) = dot(f, eye);
    return r;
}

inline Mat4 transpose(const Mat4& a) {
    Mat4 r;
    for (int c = 0; c < 4; ++c)
        for (int row = 0; row < 4; ++row) r.at(c, row) = a.at(row, c);
    return r;
}

inline Mat4 inverse(const Mat4& in) {
    const float* a = in.m;
    float inv[16];
    inv[0]  =  a[5]*a[10]*a[15] - a[5]*a[11]*a[14] - a[9]*a[6]*a[15] + a[9]*a[7]*a[14] + a[13]*a[6]*a[11] - a[13]*a[7]*a[10];
    inv[4]  = -a[4]*a[10]*a[15] + a[4]*a[11]*a[14] + a[8]*a[6]*a[15] - a[8]*a[7]*a[14] - a[12]*a[6]*a[11] + a[12]*a[7]*a[10];
    inv[8]  =  a[4]*a[9]*a[15]  - a[4]*a[11]*a[13] - a[8]*a[5]*a[15] + a[8]*a[7]*a[13] + a[12]*a[5]*a[11] - a[12]*a[7]*a[9];
    inv[12] = -a[4]*a[9]*a[14]  + a[4]*a[10]*a[13] + a[8]*a[5]*a[14] - a[8]*a[6]*a[13] - a[12]*a[5]*a[10] + a[12]*a[6]*a[9];
    inv[1]  = -a[1]*a[10]*a[15] + a[1]*a[11]*a[14] + a[9]*a[2]*a[15] - a[9]*a[3]*a[14] - a[13]*a[2]*a[11] + a[13]*a[3]*a[10];
    inv[5]  =  a[0]*a[10]*a[15] - a[0]*a[11]*a[14] - a[8]*a[2]*a[15] + a[8]*a[3]*a[14] + a[12]*a[2]*a[11] - a[12]*a[3]*a[10];
    inv[9]  = -a[0]*a[9]*a[15]  + a[0]*a[11]*a[13] + a[8]*a[1]*a[15] - a[8]*a[3]*a[13] - a[12]*a[1]*a[11] + a[12]*a[3]*a[9];
    inv[13] =  a[0]*a[9]*a[14]  - a[0]*a[10]*a[13] - a[8]*a[1]*a[14] + a[8]*a[2]*a[13] + a[12]*a[1]*a[10] - a[12]*a[2]*a[9];
    inv[2]  =  a[1]*a[6]*a[15]  - a[1]*a[7]*a[14]  - a[5]*a[2]*a[15] + a[5]*a[3]*a[14] + a[13]*a[2]*a[7]  - a[13]*a[3]*a[6];
    inv[6]  = -a[0]*a[6]*a[15]  + a[0]*a[7]*a[14]  + a[4]*a[2]*a[15] - a[4]*a[3]*a[14] - a[12]*a[2]*a[7]  + a[12]*a[3]*a[6];
    inv[10] =  a[0]*a[5]*a[15]  - a[0]*a[7]*a[13]  - a[4]*a[1]*a[15] + a[4]*a[3]*a[13] + a[12]*a[1]*a[7]  - a[12]*a[3]*a[5];
    inv[14] = -a[0]*a[5]*a[14]  + a[0]*a[6]*a[13]  + a[4]*a[1]*a[14] - a[4]*a[2]*a[13] - a[12]*a[1]*a[6]  + a[12]*a[2]*a[5];
    inv[3]  = -a[1]*a[6]*a[11]  + a[1]*a[7]*a[10]  + a[5]*a[2]*a[11] - a[5]*a[3]*a[10] - a[9]*a[2]*a[7]   + a[9]*a[3]*a[6];
    inv[7]  =  a[0]*a[6]*a[11]  - a[0]*a[7]*a[10]  - a[4]*a[2]*a[11] + a[4]*a[3]*a[10] + a[8]*a[2]*a[7]   - a[8]*a[3]*a[6];
    inv[11] = -a[0]*a[5]*a[11]  + a[0]*a[7]*a[9]   + a[4]*a[1]*a[11] - a[4]*a[3]*a[9]  - a[8]*a[1]*a[7]   + a[8]*a[3]*a[5];
    inv[15] =  a[0]*a[5]*a[10]  - a[0]*a[6]*a[9]   - a[4]*a[1]*a[10] + a[4]*a[2]*a[9]  + a[8]*a[1]*a[6]   - a[8]*a[2]*a[5];

    float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
    Mat4 out;
    if (std::fabs(det) < 1e-20f) return out;
    float d = 1.0f / det;
    for (int i = 0; i < 16; ++i) out.m[i] = inv[i] * d;
    return out;
}

// Upper-left 3x3 of inverse-transpose, packed as 3 columns of 3 floats.
inline void normalMatrix3(const Mat4& model, float out[9]) {
    Mat4 it = transpose(inverse(model));
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) out[c * 3 + r] = it.at(c, r);
}

}  // namespace m3

// ---------------------------------------------------------------------------
//  math3d.h  -  minimal column-major 4x4 / quaternion helpers used by the player
//  Written for old compilers: no C++11 required beyond nothing, no <cmath> tricks.
// ---------------------------------------------------------------------------
#ifndef MATH3D_H
#define MATH3D_H

#include <cmath>

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float ax, float ay, float az) : x(ax), y(ay), z(az) {}
};

inline Vec3 operator+(const Vec3& a, const Vec3& b) { return Vec3(a.x + b.x, a.y + b.y, a.z + b.z); }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return Vec3(a.x - b.x, a.y - b.y, a.z - b.z); }
inline Vec3 operator*(const Vec3& a, float s) { return Vec3(a.x * s, a.y * s, a.z * s); }
inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) {
    return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline float Length(const Vec3& a) { return std::sqrt(Dot(a, a)); }
inline Vec3 Normalize(const Vec3& a) {
    float l = Length(a);
    if (l <= 1e-8f) return Vec3(0, 0, 0);
    return a * (1.0f / l);
}

// Column-major, exactly what glUniformMatrix4fv wants with transpose = GL_FALSE.
struct Mat4 {
    float m[16];
    Mat4() { Identity(); }
    void Identity() {
        for (int i = 0; i < 16; ++i) m[i] = 0.0f;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
    }
    float& At(int row, int col) { return m[col * 4 + row]; }
    float At(int row, int col) const { return m[col * 4 + row]; }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += a.At(row, k) * b.At(k, col);
            r.At(row, col) = s;
        }
    }
    return r;
}

inline Mat4 Translation(const Vec3& t) {
    Mat4 r;
    r.At(0, 3) = t.x; r.At(1, 3) = t.y; r.At(2, 3) = t.z;
    return r;
}

inline Mat4 Scaling(const Vec3& s) {
    Mat4 r;
    r.At(0, 0) = s.x; r.At(1, 1) = s.y; r.At(2, 2) = s.z;
    return r;
}

// Quaternion stored as (x, y, z, w), same layout as glTF.
struct Quat {
    float x, y, z, w;
    Quat() : x(0), y(0), z(0), w(1) {}
    Quat(float ax, float ay, float az, float aw) : x(ax), y(ay), z(az), w(aw) {}
};

inline Quat NormalizeQuat(const Quat& q) {
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l <= 1e-8f) return Quat(0, 0, 0, 1);
    return Quat(q.x / l, q.y / l, q.z / l, q.w / l);
}

inline Mat4 QuatToMat4(const Quat& q0) {
    Quat q = NormalizeQuat(q0);
    Mat4 r;
    float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    r.At(0, 0) = 1 - 2 * (yy + zz); r.At(0, 1) = 2 * (xy - wz);     r.At(0, 2) = 2 * (xz + wy);
    r.At(1, 0) = 2 * (xy + wz);     r.At(1, 1) = 1 - 2 * (xx + zz); r.At(1, 2) = 2 * (yz - wx);
    r.At(2, 0) = 2 * (xz - wy);     r.At(2, 1) = 2 * (yz + wx);     r.At(2, 2) = 1 - 2 * (xx + yy);
    return r;
}

inline Mat4 ComposeTRS(const Vec3& t, const Quat& r, const Vec3& s) {
    Mat4 out = Translation(t) * QuatToMat4(r) * Scaling(s);
    return out;
}

inline Quat Slerp(const Quat& a0, const Quat& b0, float t) {
    Quat a = NormalizeQuat(a0), b = NormalizeQuat(b0);
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0.0f) { b = Quat(-b.x, -b.y, -b.z, -b.w); d = -d; }
    if (d > 0.9995f) {
        Quat r(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
               a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
        return NormalizeQuat(r);
    }
    float theta = std::acos(d);
    float s = std::sin(theta);
    float wa = std::sin((1 - t) * theta) / s;
    float wb = std::sin(t * theta) / s;
    return NormalizeQuat(Quat(a.x * wa + b.x * wb, a.y * wa + b.y * wb,
                              a.z * wa + b.z * wb, a.w * wa + b.w * wb));
}

inline Mat4 Perspective(float fovyRad, float aspect, float znear, float zfar) {
    Mat4 r;
    float f = 1.0f / std::tan(fovyRad * 0.5f);
    for (int i = 0; i < 16; ++i) r.m[i] = 0.0f;
    r.At(0, 0) = f / aspect;
    r.At(1, 1) = f;
    r.At(2, 2) = (zfar + znear) / (znear - zfar);
    r.At(2, 3) = (2.0f * zfar * znear) / (znear - zfar);
    r.At(3, 2) = -1.0f;
    return r;
}

inline Mat4 LookAt(const Vec3& eye, const Vec3& center, const Vec3& up) {
    Vec3 f = Normalize(center - eye);
    Vec3 s = Normalize(Cross(f, up));
    Vec3 u = Cross(s, f);
    Mat4 r;
    r.At(0, 0) = s.x;  r.At(0, 1) = s.y;  r.At(0, 2) = s.z;  r.At(0, 3) = -Dot(s, eye);
    r.At(1, 0) = u.x;  r.At(1, 1) = u.y;  r.At(1, 2) = u.z;  r.At(1, 3) = -Dot(u, eye);
    r.At(2, 0) = -f.x; r.At(2, 1) = -f.y; r.At(2, 2) = -f.z; r.At(2, 3) = Dot(f, eye);
    return r;
}

// General 4x4 inverse (cofactor based). Enough for node / bind matrices.
inline Mat4 Inverse(const Mat4& mm) {
    const float* m = mm.m;
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] +
             m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] -
             m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] +
             m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] -
              m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] -
             m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] +
             m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] -
             m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] +
              m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] +
             m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] -
             m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] +
              m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] -
              m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
             m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
             m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] -
              m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] +
              m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    Mat4 out;
    if (std::fabs(det) < 1e-12f) return out; // singular: identity
    float invDet = 1.0f / det;
    for (int i = 0; i < 16; ++i) out.m[i] = inv[i] * invDet;
    return out;
}

// Upper-left 3x3 of the inverse transpose, for lighting; row-major mat3 array.
inline void NormalMatrix(const Mat4& model, float out[9]) {
    Mat4 inv = Inverse(model);
    // inverse-transpose of upper-left 3x3 == upper-left 3x3 of inverse^T
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            out[r * 3 + c] = inv.At(c, r);
}

inline Vec3 TransformPoint(const Mat4& m, const Vec3& p) {
    float x = m.At(0, 0) * p.x + m.At(0, 1) * p.y + m.At(0, 2) * p.z + m.At(0, 3);
    float y = m.At(1, 0) * p.x + m.At(1, 1) * p.y + m.At(1, 2) * p.z + m.At(1, 3);
    float z = m.At(2, 0) * p.x + m.At(2, 1) * p.y + m.At(2, 2) * p.z + m.At(2, 3);
    return Vec3(x, y, z);
}

#endif // MATH3D_H

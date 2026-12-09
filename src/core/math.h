#pragma once

#include <cmath>
#include <numbers>

namespace garfield::core {

struct Vec3 {
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;

    friend Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
    friend bool operator==(const Vec3&, const Vec3&) = default;
};

inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// Affine Abbildung wie eine RwMatrix: (x, y, z) wird zu x*right + y*up + z*at + position.
struct Frame {
    Vec3 right{1.0F, 0.0F, 0.0F};
    Vec3 up{0.0F, 1.0F, 0.0F};
    Vec3 at{0.0F, 0.0F, 1.0F};
    Vec3 position{};

    Vec3 direction(Vec3 v) const { return right * v.x + up * v.y + at * v.z; }
    Vec3 point(Vec3 p) const { return direction(p) + position; }

    // Erst diese Abbildung, dann `outer` (Kind -> Eltern).
    Frame then(const Frame& outer) const {
        return {outer.direction(right), outer.direction(up), outer.direction(at), outer.point(position)};
    }
};

// Einheitsquaternion einer Drehung.
struct Quat {
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    float w = 1.0F;
};

// Drehung um `q`, danach Verschiebung.
inline Frame quatFrame(Quat q, Vec3 position) {
    const auto [x, y, z, w] = q;
    return {{1.0F - 2.0F * (y * y + z * z), 2.0F * (x * y + w * z), 2.0F * (x * z - w * y)},
            {2.0F * (x * y - w * z), 1.0F - 2.0F * (x * x + z * z), 2.0F * (y * z + w * x)},
            {2.0F * (x * z + w * y), 2.0F * (y * z - w * x), 1.0F - 2.0F * (x * x + y * y)},
            position};
}

// Zwischenwert zweier Drehungen auf dem kürzeren Weg (normiert linear).
inline Quat blend(Quat a, Quat b, float t) {
    const float sign = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0F ? -1.0F : 1.0F;
    Quat q{a.x + (b.x * sign - a.x) * t, a.y + (b.y * sign - a.y) * t, a.z + (b.z * sign - a.z) * t,
           a.w + (b.w * sign - a.w) * t};
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return length > 0.0F ? Quat{q.x / length, q.y / length, q.z / length, q.w / length} : a;
}

// Platzierung aus Euler-Winkeln in Grad: Drehung um X, dann Y, dann Z, danach Verschiebung.
// Der Drehsinn um Y ist an den Daten gemessen; die Reihenfolge der Achsen ist eine Annahme.
inline Frame eulerFrame(Vec3 degrees, Vec3 position) {
    constexpr float kRadians = std::numbers::pi_v<float> / 180.0F;
    const float cx = std::cos(degrees.x * kRadians), sx = std::sin(degrees.x * kRadians);
    const float cy = std::cos(degrees.y * kRadians), sy = std::sin(degrees.y * kRadians);
    const float cz = std::cos(degrees.z * kRadians), sz = std::sin(degrees.z * kRadians);

    const Frame aroundX{{1.0F, 0.0F, 0.0F}, {0.0F, cx, sx}, {0.0F, -sx, cx}, {}};
    const Frame aroundY{{cy, 0.0F, -sy}, {0.0F, 1.0F, 0.0F}, {sy, 0.0F, cy}, {}};
    const Frame aroundZ{{cz, sz, 0.0F}, {-sz, cz, 0.0F}, {0.0F, 0.0F, 1.0F}, {}};

    Frame result = aroundX.then(aroundY).then(aroundZ);
    result.position = position;
    return result;
}

// Starre Transformation eines Root-Nodes: Drehung um die Hochachse (Y), danach Verschiebung.
// Drehsinn wie in den .ape-Daten gemessen: x' = x*cos + z*sin, z' = -x*sin + z*cos.
class Transform {
public:
    Transform() = default;
    Transform(float yawDegrees, Vec3 translation)
        : translation_(translation), yawDegrees_(yawDegrees) {
        const float radians = yawDegrees * std::numbers::pi_v<float> / 180.0F;
        cos_ = std::cos(radians);
        sin_ = std::sin(radians);
    }

    Vec3 direction(Vec3 v) const { return {v.x * cos_ + v.z * sin_, v.y, v.z * cos_ - v.x * sin_}; }

    Vec3 point(Vec3 p) const { return direction(p) + translation_; }

    // Ausdehnung einer achsparallelen Box nach der Drehung (wieder achsparallel).
    Vec3 extent(Vec3 e) const {
        const float c = std::abs(cos_);
        const float s = std::abs(sin_);
        return {e.x * c + e.z * s, e.y, e.x * s + e.z * c};
    }

    float yawDegrees() const { return yawDegrees_; }
    Vec3 translation() const { return translation_; }

private:
    Vec3 translation_{};
    float yawDegrees_ = 0.0F;
    float cos_ = 1.0F;
    float sin_ = 0.0F;
};

}  // namespace garfield::core

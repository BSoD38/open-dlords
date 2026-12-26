#pragma once

#include <cmath>

namespace odl::formats {

struct Vec3 {
    float x = 0;
    float y = 0;
    float z = 0;

    bool operator==(const Vec3&) const = default;
};

constexpr Vec3 operator+(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

constexpr Vec3 operator-(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

constexpr Vec3 operator*(const Vec3& a, float scale) {
    return {a.x * scale, a.y * scale, a.z * scale};
}

constexpr float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

constexpr Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float length(const Vec3& a) {
    return std::sqrt(dot(a, a));
}

// 0 = x, 1 = y, 2 = z.
constexpr float component(const Vec3& a, int axis) {
    return axis == 0 ? a.x : axis == 1 ? a.y : a.z;
}

// From the axes of the game's model and level files, Z up, to the world's, Y up.
constexpr Vec3 to_world_axes(const Vec3& a) {
    return {a.x, a.z, -a.y};
}

} // namespace odl::formats

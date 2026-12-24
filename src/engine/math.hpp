#pragma once

#include <algorithm>
#include <math.h>

namespace afterlife {

constexpr float kPi = 3.14159265358979323846f;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    Vec3 operator+(Vec3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec3 operator-(Vec3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(Vec3 b) { x += b.x; y += b.y; z += b.z; return *this; }
};

inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float Length(Vec3 v) { return sqrtf(Dot(v, v)); }
inline Vec3 Normalize(Vec3 v) {
    const float length = Length(v);
    return length > 0.00001f ? v / length : Vec3{};
}
inline float Clamp(float value, float low, float high) { return std::max(low, std::min(value, high)); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline Vec3 Lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline float DistanceSquared(Vec3 a, Vec3 b) { const Vec3 d = a - b; return Dot(d, d); }
inline float DegreesToRadians(float degrees) { return degrees * (kPi / 180.0f); }

// Game yaw convention: yaw 0 faces world -Z, increasing yaw turns toward +X.
inline Vec3 HeadingFromYaw(float yaw) { return {sinf(yaw), 0.0f, -cosf(yaw)}; }
inline Vec3 RightFromYaw(float yaw) { return {cosf(yaw), 0.0f, sinf(yaw)}; }
inline Vec3 FollowCameraOffset(float yaw, float horizontalDistance, float verticalOffset) {
    const Vec3 heading = HeadingFromYaw(yaw);
    return {-heading.x * horizontalDistance, verticalOffset,
            -heading.z * horizontalDistance};
}
inline Vec3 CameraRelativeMove(float yaw, float strafe, float forward) {
    Vec3 move = RightFromYaw(yaw) * strafe + HeadingFromYaw(yaw) * forward;
    const float magnitude = sqrtf(move.x * move.x + move.z * move.z);
    if (magnitude > 1.0f) move = move / magnitude;
    return move;
}
inline float YawFromDirection(float directionX, float directionZ) {
    return atan2f(directionX, -directionZ);
}
inline Vec3 RotateByGameYaw(Vec3 value, float yaw) {
    const float c = cosf(yaw), s = sinf(yaw);
    return {value.x * c - value.z * s, value.y, value.x * s + value.z * c};
}

}  // namespace afterlife

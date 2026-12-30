#pragma once
#include <cmath>

// A position or a direction in the scene.
struct Vec3
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;

	Vec3() = default;
	Vec3(float p_x, float p_y, float p_z) : x(p_x), y(p_y), z(p_z) {}

	Vec3 operator+(const Vec3& p_other) const { return Vec3(x + p_other.x, y + p_other.y, z + p_other.z); }
	Vec3 operator-(const Vec3& p_other) const { return Vec3(x - p_other.x, y - p_other.y, z - p_other.z); }
	Vec3 operator*(float p_factor) const { return Vec3(x * p_factor, y * p_factor, z * p_factor); }
};

inline float dot(const Vec3& p_a, const Vec3& p_b)
{
	return p_a.x * p_b.x + p_a.y * p_b.y + p_a.z * p_b.z;
}

inline Vec3 cross(const Vec3& p_a, const Vec3& p_b)
{
	return Vec3(p_a.y * p_b.z - p_a.z * p_b.y, p_a.z * p_b.x - p_a.x * p_b.z, p_a.x * p_b.y - p_a.y * p_b.x);
}

inline float length(const Vec3& p_a)
{
	return std::sqrt(dot(p_a, p_a));
}

inline Vec3 normalize(const Vec3& p_a)
{
	return p_a * (1.0f / std::fmax(length(p_a), 1e-12f));
}
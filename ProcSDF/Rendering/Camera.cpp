#include "Rendering/Camera.h"
#include <algorithm>
#include <cmath>

static const float RADIANS = 3.14159265f / 180.0f;

void Camera::getRotation(float p_rotation[9]) const
{
	const float l_sinYaw = std::sin(m_yaw * RADIANS), l_cosYaw = std::cos(m_yaw * RADIANS);
	const float l_sinPitch = std::sin(m_pitch * RADIANS), l_cosPitch = std::cos(m_pitch * RADIANS);
	const float l_rotation[9] = {
		l_cosYaw, 0.0f, -l_sinYaw,
		-l_sinPitch * l_sinYaw, l_cosPitch, -l_sinPitch * l_cosYaw,
		l_cosPitch * l_sinYaw, l_sinPitch, l_cosPitch * l_cosYaw
	};
	std::copy(l_rotation, l_rotation + 9, p_rotation);
}

void Camera::orbit(float p_x, float p_y)
{
	float l_rotation[9];
	getRotation(l_rotation);
	for (int i = 0; i < 3; i++)
	{
		m_origin[i] -= l_rotation[6 + i] * m_distance;
	}

	m_yaw = std::remainder(m_yaw - p_x * 180.0f, 360.0f);
	m_pitch = std::min(std::max(m_pitch + p_y * 180.0f, -89.0f), 89.0f);

	getRotation(l_rotation);
	for (int i = 0; i < 3; i++)
	{
		m_origin[i] += l_rotation[6 + i] * m_distance;
	}
}

void Camera::pan(float p_x, float p_y, float p_focalLength)
{
	float l_rotation[9];
	getRotation(l_rotation);
	// The shorter side of the picture is 2 units at the focal length, so this much at the point we look at.
	const float l_size = 2.0f * m_distance / std::max(p_focalLength, 0.01f);
	for (int i = 0; i < 3; i++)
	{
		m_origin[i] += (l_rotation[3 + i] * p_y - l_rotation[i] * p_x) * l_size;
	}
}

void Camera::zoom(float p_factor)
{
	float l_rotation[9];
	getRotation(l_rotation);
	const float l_distance = std::min(std::max(m_distance * p_factor, 0.05f), 5000.0f);
	for (int i = 0; i < 3; i++)
	{
		m_origin[i] += l_rotation[6 + i] * (l_distance - m_distance);
	}
	m_distance = l_distance;
}

void Camera::aimAtCenter()
{
	float l_rotation[9];
	getRotation(l_rotation);
	const float l_distance = l_rotation[6] * m_origin[0] + l_rotation[7] * m_origin[1] + l_rotation[8] * m_origin[2];
	// The middle of the world can also be behind us.
	m_distance = l_distance > 0.5f ? l_distance : 5.0f;
}

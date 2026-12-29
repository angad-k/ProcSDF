#pragma once

// Looks at a point that it can turn around. That point is m_distance straight ahead.
class Camera
{
public:
	float m_origin[3] = { 0.0f, 0.0f, 5.0f };
	// In degrees. The camera looks along the negative z axis when both are 0.
	float m_yaw = 0.0f;
	float m_pitch = 0.0f;
	float m_distance = 5.0f;
	float m_focalLength = 1.0f;

	// How the camera is turned, as the columns of a matrix: to the right, up and backwards.
	void getRotation(float p_rotation[9]) const;

	// These take a mouse movement as a part of the shorter side of the picture.
	void orbit(float p_x, float p_y);
	void pan(float p_x, float p_y);
	// Above 1 moves away from the point it looks at, below 1 moves closer.
	void zoom(float p_factor);
	// Picks the point on the line of sight that is closest to the middle of the world.
	void aimAtCenter();
};

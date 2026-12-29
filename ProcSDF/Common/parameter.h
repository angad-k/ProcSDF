#pragma once
#include <string>

// The numbers that a node or a material lets you drag.
// There are no limits when m_min and m_max are the same.
struct FloatParameter
{
	std::string m_label;
	float m_value = 0.0f;
	float m_speed = 0.01f;
	float m_min = 0.0f;
	float m_max = 0.0f;
};

struct Float3Parameter
{
	std::string m_label;
	float m_value[3] = { 0.0f, 0.0f, 0.0f };
};

// A value that the generated shader reads.
struct Uniform
{
	std::string m_name;
	int m_size = 1; // how many of the values are used
	float m_values[3] = { 0.0f, 0.0f, 0.0f };

	Uniform(const std::string& p_name, float p_x) : m_name(p_name), m_size(1), m_values{ p_x, 0.0f, 0.0f } {}
	Uniform(const std::string& p_name, float p_x, float p_y) : m_name(p_name), m_size(2), m_values{ p_x, p_y, 0.0f } {}
	Uniform(const std::string& p_name, const float* p_xyz) : m_name(p_name), m_size(3), m_values{ p_xyz[0], p_xyz[1], p_xyz[2] } {}
};

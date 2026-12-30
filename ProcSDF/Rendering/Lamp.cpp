#include "Rendering/Lamp.h"
#include <algorithm>
#include <cmath>
#include <string>
#include "Scene/Extent.h"
#include "Scene/Node.h"

static const float PI = 3.14159265f;

static float getValue(const Node* p_node, const std::string& p_key, int p_number = 0)
{
	for (const Parameter& l_parameter : p_node->m_parameters)
	{
		if (l_parameter.m_key == p_key)
		{
			return std::abs(l_parameter.m_numbers.at(p_number).get());
		}
	}
	return 0.0f;
}

static float getBoxSurface(float p_x, float p_y, float p_z)
{
	return 2.0f * (p_x * p_y + p_y * p_z + p_z * p_x);
}

static float getBoxSurface(const Node* p_node)
{
	const Extent l_box = getExtent(p_node);
	return getBoxSurface(l_box.m_max[0] - l_box.m_min[0], l_box.m_max[1] - l_box.m_min[1], l_box.m_max[2] - l_box.m_min[2]);
}

// The area of all of its surface, roughly.
static float getSurface(const Node* p_node)
{
	const std::string& l_type = p_node->m_type->m_name;
	const float l_radius = getValue(p_node, "radius");
	if (l_type == "Sphere")
	{
		return 4.0f * PI * l_radius * l_radius;
	}
	if (l_type == "Box" || l_type == "RoundBox")
	{
		return getBoxSurface(getValue(p_node, "size", 0), getValue(p_node, "size", 1), getValue(p_node, "size", 2));
	}
	if (l_type == "Cylinder" || l_type == "Capsule")
	{
		float l_length = 0.0f;
		for (const Parameter& l_start : p_node->m_parameters)
		{
			for (const Parameter& l_end : p_node->m_parameters)
			{
				if (l_start.m_key == "start" && l_end.m_key == "end")
				{
					l_length = std::hypot(l_end.m_numbers[0].get() - l_start.m_numbers[0].get(), l_end.m_numbers[1].get() - l_start.m_numbers[1].get(),
						l_end.m_numbers[2].get() - l_start.m_numbers[2].get());
				}
			}
		}
		return 2.0f * PI * l_radius * (l_length + (l_type == "Capsule" ? 2.0f : 1.0f) * l_radius);
	}
	if (l_type == "Cone")
	{
		return PI * l_radius * (l_radius + std::hypot(l_radius, getValue(p_node, "height")));
	}
	if (l_type == "Torus")
	{
		return 4.0f * PI * PI * l_radius * getValue(p_node, "tube");
	}

	const bool l_hasInputs = std::all_of(p_node->m_inputs.begin(), p_node->m_inputs.end(), [](const Node* p_input) { return p_input != nullptr; });
	if (!p_node->m_inputs.empty() && l_hasInputs)
	{
		if (l_type == "Union")
		{
			return getSurface(p_node->m_inputs[0]) + getSurface(p_node->m_inputs[1]);
		}
		if (p_node->is(NodeKind::OBJECT) || l_type == "Subtraction" || l_type == "Translation" || l_type == "Rotation_X" || l_type == "Rotation_Y" || l_type == "Rotation_Z")
		{
			return getSurface(p_node->m_inputs[0]);
		}
		if (l_type == "Scale")
		{
			return getSurface(p_node->m_inputs[0]) * getValue(p_node, "factor") * getValue(p_node, "factor");
		}
	}
	// Something in between for whatever else there is.
	return 0.5f * getBoxSurface(p_node);
}

static bool isBall(const Node* p_node)
{
	while (p_node && (p_node->is(NodeKind::TRANSFORM) || p_node->is(NodeKind::OBJECT)))
	{
		const std::string& l_type = p_node->m_type->m_name;
		if (l_type == "Repeat" || l_type == "Mirror" || l_type == "Twist" || l_type == "Bend" || p_node->m_type->m_isCustom)
		{
			return false;
		}
		p_node = p_node->m_inputs[0];
	}
	return p_node && p_node->m_type->m_name == "Sphere";
}

std::vector<Uniform> getLampUniforms(const Node* p_object)
{
	const Extent l_box = getExtent(p_object);
	float l_center[3], l_reach[3];
	bool l_isKnown = true;
	for (int i = 0; i < 3; i++)
	{
		l_center[i] = 0.5f * (l_box.m_min[i] + l_box.m_max[i]);
		l_reach[i] = 0.5f * (l_box.m_max[i] - l_box.m_min[i]);
		l_isKnown = l_isKnown && l_reach[i] < 0.5f * Extent::UNKNOWN;
	}
	// What a shape without dents covers when you look at it is a quarter of its surface on average, and that goes for its
	// box as well.
	const float l_fill = !l_isKnown ? 0.0f : isBall(p_object) ? -1.0f : std::min(getSurface(p_object) / std::max(getBoxSurface(p_object), 1e-9f), 1.0f);

	const std::string l_name = "u_" + p_object->getVariableName();
	return { Uniform(l_name + "_center", l_center[0], l_center[1], l_center[2]), Uniform(l_name + "_reach", l_reach[0], l_reach[1], l_reach[2]), Uniform(l_name + "_fill", l_fill) };
}

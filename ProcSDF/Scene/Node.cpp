#include "Scene/Node.h"
#include <algorithm>
#include <cmath>
#include "Rendering/ShaderGenerator.h"
#include "Rendering/TextAtlas.h"
#include "Scene/Extent.h"

void Node::changeType(const NodeTypePointer& p_type)
{
	m_parameters = takeOverValues(p_type->m_parameters, m_parameters, m_type->m_parameters);
	m_inputs.resize(p_type->m_inputs.size(), nullptr);
	m_type = p_type;
}

std::string Node::getVariableName() const
{
	return ShaderGenerator::toIdentifier(m_type->m_name + "_" + std::to_string(m_ID));
}

std::string Node::getUniformName(const Parameter& p_parameter) const
{
	return ShaderGenerator::toIdentifier("u_" + getVariableName() + "_" + p_parameter.m_key);
}

std::string Node::getTextUniformName() const
{
	return ShaderGenerator::toIdentifier("u_" + getVariableName() + "_text");
}

// Compilers need a lot of time and memory for what a shader works out again and again although it is the same for every
// position. So some functions get such numbers instead of their parameters.
std::vector<Uniform> Node::getUniforms() const
{
	if (m_type->m_changesDistance || m_type->m_hasPlaces)
	{
		return getTransformUniforms(this);
	}
	std::vector<Uniform> l_uniforms;
	if (m_type->m_hasText)
	{
		l_uniforms.push_back(TextAtlas::getSingleton()->getPlace(getTextUniformName(), m_text));
	}
	for (const Parameter& l_parameter : m_parameters)
	{
		l_uniforms.push_back(l_parameter.getUniform(getUniformName(l_parameter)));
	}
	if (m_type->m_isCustom)
	{
		return l_uniforms;
	}

	const std::string& l_type = m_type->m_name;
	const auto l_make = [&](const std::string& p_key, auto... p_values) {
		return Uniform("u_" + getVariableName() + "_" + p_key, p_values...);
	};
	if (l_type == "Cylinder" || l_type == "Capsule")
	{
		const float* l_start = l_uniforms[0].m_values;
		const float* l_end = l_uniforms[1].m_values;
		const float l_way[3] = { l_end[0] - l_start[0], l_end[1] - l_start[1], l_end[2] - l_start[2] };
		const float l_length = std::sqrt(l_way[0] * l_way[0] + l_way[1] * l_way[1] + l_way[2] * l_way[2]);
		// Without a length there is no direction, and it is a ball.
		const float l_unit = l_length > 1e-4f ? 1.0f / l_length : 0.0f;
		return {
			l_make("middle", 0.5f * (l_start[0] + l_end[0]), 0.5f * (l_start[1] + l_end[1]), 0.5f * (l_start[2] + l_end[2])),
			l_make("axis", l_way[0] * l_unit, l_way[1] * l_unit, l_way[2] * l_unit),
			l_make("size", l_uniforms[2].m_values[0], 0.5f * l_length)
		};
	}
	if (l_type == "RoundBox")
	{
		const float* l_size = l_uniforms[0].m_values;
		// The corners can't be rounder than half of the shortest side.
		const float l_corner = std::min(l_uniforms[1].m_values[0], 0.5f * std::min({ l_size[0], l_size[1], l_size[2] }));
		return { l_make("corner", l_corner), l_make("inside", l_size[0] - 2.0f * l_corner, l_size[1] - 2.0f * l_corner, l_size[2] - 2.0f * l_corner) };
	}
	if (l_type == "Cone")
	{
		const float l_radius = std::max(l_uniforms[0].m_values[0], 0.001f), l_height = std::max(l_uniforms[1].m_values[0], 0.001f);
		return { l_make("size", l_radius, l_height, 1.0f / (l_radius * l_radius + l_height * l_height)) };
	}
	if (is(NodeKind::OPERATION) && m_parameters[0].m_key == "blend")
	{
		const float l_blend = std::max(l_uniforms[0].m_values[0], 1e-6f);
		return { l_make("blend", l_blend, 0.25f / l_blend) };
	}
	return l_uniforms;
}

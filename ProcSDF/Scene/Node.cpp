#include "Scene/Node.h"
#include "Rendering/ShaderGenerator.h"
#include "Scene/Extent.h"

std::string Node::getVariableName() const
{
	return ShaderGenerator::toIdentifier(m_type->m_name + "_" + std::to_string(m_ID));
}

std::string Node::getUniformName(const Parameter& p_parameter) const
{
	return ShaderGenerator::toIdentifier("u_" + getVariableName() + "_" + p_parameter.m_key);
}

std::vector<Uniform> Node::getUniforms() const
{
	if (m_type->m_lookups > 0)
	{
		return getLookupUniforms(this);
	}
	std::vector<Uniform> l_uniforms;
	for (const Parameter& l_parameter : m_parameters)
	{
		l_uniforms.push_back(l_parameter.getUniform(getUniformName(l_parameter)));
	}
	return l_uniforms;
}

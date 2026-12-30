#include "Scene/Node.h"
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

std::vector<Uniform> Node::getUniforms() const
{
	if (m_type->m_lookups > 0)
	{
		return getLookupUniforms(this);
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
	return l_uniforms;
}

#include "CustomMaterial.h"

CustomMaterial::CustomMaterial(const std::string& p_fileContent)
{
	const custom::Header l_header = custom::parseHeader(p_fileContent);
	m_materialType = material_type::CUSTOM;
	m_customName = l_header.name;
	for (const std::string& l_label : l_header.vec3Params)
	{
		addFloat3(l_label);
	}
	for (const std::string& l_label : l_header.floatParams)
	{
		addFloat(l_label, 0.0f, 0.0f, 0.0f);
	}
}

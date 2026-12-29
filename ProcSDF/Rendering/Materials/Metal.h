#pragma once
#include "Material.h"
class Metal : public Material
{
public:
	Metal()
	{
		m_materialType = material_type::METAL;
		addFloat("Roughness", 0.0f, 0.0f, 1.0f);
	}
};

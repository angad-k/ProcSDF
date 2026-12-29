#pragma once
#include "Material.h"
class Light : public Material
{
public:
	Light()
	{
		m_materialType = material_type::LIGHT;
		addFloat("Energy", 1.0f, 0.0f, 100.0f);
	}
};

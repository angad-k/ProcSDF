#pragma once
#include "Material.h"
class Dielectric : public Material
{
public:
	Dielectric()
	{
		m_materialType = material_type::DIELECTRIC;
		addFloat("IOR", 1.5f, 0.1f, 3.0f);
		addFloat("Roughness", 0.0f, 0.0f, 1.0f);
	}
};

#pragma once
#include "Common/custom.h"
#include "Material.h"

class CustomMaterial : public Material {
	std::string m_customName;
public:
	CustomMaterial(const std::string& p_fileContent);

	const std::string& getCustomName() const
	{
		return m_customName;
	}
};

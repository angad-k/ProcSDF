#pragma once
#include <string>
#include <vector>
#include "Common/constant.h"
#include "Common/parameter.h"

class Material
{
	int m_ID = 0;
	std::string m_name;
	float m_color[3] = { 1.0f, 0.0f, 0.0f };
	bool m_isBeingEdited = false;

	std::string getUniformName(const std::string& p_label) const;
protected:
	void addFloat(const std::string& p_label, float p_default, float p_min, float p_max);
	void addFloat3(const std::string& p_label);
public:
	std::string m_materialType;
	std::vector<Float3Parameter> m_float3s;
	std::vector<FloatParameter> m_floats;

	virtual ~Material() = default;

	// Returns true when the user wants it deleted.
	bool draw(bool p_canDelete);

	int getID() const
	{
		return m_ID;
	}
	void setID(int p_ID)
	{
		m_ID = p_ID;
		m_name = "Material#" + std::to_string(p_ID);
	}

	const std::string& getName() const
	{
		return m_name;
	}
	void setName(const std::string& p_name)
	{
		m_name = p_name;
	}

	const float* getColor() const
	{
		return m_color;
	}
	void setColor(const float* p_color)
	{
		std::copy(p_color, p_color + 3, m_color);
	}

	std::string getColorName() const
	{
		return "color_" + std::to_string(m_ID);
	}
	std::vector<Uniform> getUniforms() const;
	// The color, unless it isn't wanted, and the parameters as they go into the scatter function.
	std::string getArguments(bool p_includeColor) const;
};

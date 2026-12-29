#pragma once
#include <string>
#include <vector>
#include "Common/parameter.h"

// Parameters of the scene itself, under a heading. The shader gets them as u_<group>_<parameter>, for instance u_sky_top.
struct SettingGroup
{
	// In files and in the shader, so it has to stay the same.
	std::string m_key;
	// What people read.
	std::string m_label;
	std::string m_description;
	std::vector<Parameter> m_parameters;
	// Most people never need these.
	bool m_isAdvanced = false;

	std::string getUniformName(const Parameter& p_parameter) const
	{
		return "u_" + m_key + "_" + p_parameter.m_key;
	}
	// Everything about them that the shader needs to know, as it is right now.
	std::vector<Uniform> getUniforms() const;
};

// The settings of a new scene. Every scene has the same ones in the same order.
const std::vector<SettingGroup>& getDefaultSettings();

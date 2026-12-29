#include "Scene/Settings.h"

std::vector<Uniform> SettingGroup::getUniforms() const
{
	std::vector<Uniform> l_uniforms;
	for (const Parameter& l_parameter : m_parameters)
	{
		l_uniforms.push_back(l_parameter.getUniform(getUniformName(l_parameter)));
	}
	return l_uniforms;
}

const std::vector<SettingGroup>& getDefaultSettings()
{
	static const std::vector<SettingGroup> s_groups = {
		{ "sky", "Sky", "The light that comes from everywhere.", {
			Parameter::color("top", "Top", 1.0f, 1.0f, 1.0f),
			Parameter::color("bottom", "Bottom", 0.5f, 0.7f, 1.0f),
		} },
		{ "camera", "Camera", "Drag the picture to look around.", {
			Parameter::number("focal", "Focal length", 1.0f, 0.1f, 20.0f).describe("Higher values zoom in without moving closer."),
			Parameter::angle("turn", "Turn", 0.0f).describe("Goes around what you look at. Let it move to see all sides."),
		} },
		{ "quality", "Quality", "What a better picture is worth to you in time.", {
			Parameter::whole("samples", "Samples", 200, 1, 10000).describe("More of them make a smoother picture."),
			Parameter::whole("bounces", "Bounces", 16, 1, 100).describe("How often light can bounce off things. Glass needs a few."),
			Parameter::whole("steps", "Steps", 16, 1, 1000).describe("Raise it if edges have holes or halos."),
			Parameter::whole("distance", "View distance", 1000, 1, 100000).describe("Anything further away is sky."),
		}, true },
		{ "debug", "Debugging", "Shows where the rays of the camera give up.", {
			Parameter::toggle("bounces", "Out of bounces", false).describe("Paints those red."),
			Parameter::toggle("distance", "Out of sight", false).describe("Paints those green."),
			Parameter::toggle("steps", "Out of steps", false).describe("Paints those blue."),
		}, true },
	};
	return s_groups;
}

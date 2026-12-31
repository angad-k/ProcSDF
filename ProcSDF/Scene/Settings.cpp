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
			Parameter::color("top", "Top", 0.35f, 0.58f, 0.95f),
			Parameter::color("bottom", "Bottom", 1.0f, 0.93f, 0.86f),
			Parameter::number("strength", "Strength", 1.0f, 0.0f, 10.0f).describe("How bright it is."),
		} },
		{ "sun", "Sun", "Light from one side. It makes shadows and highlights.", {
			Parameter::number("strength", "Strength", 1.0f, 0.0f, 20.0f).describe("How bright it is. 0 turns it off."),
			Parameter::color("color", "Color", 1.0f, 0.95f, 0.87f),
			Parameter::angle("direction", "Direction", 40.0f).describe("Where it stands, in degrees around the scene."),
			Parameter::angle("height", "Height", 45.0f).describe("How high it stands. 0 is at the horizon, 90 is straight above."),
			Parameter::number("size", "Size", 3.0f, 0.0f, 30.0f, 0.05f).describe("A bigger sun makes softer shadows."),
		} },
		{ "ground", "Ground", "An endless floor under the scene.", {
			Parameter::toggle("show", "Show", false),
			Parameter::number("height", "Height", -1.0f).describe("Where it is, from the middle of the world."),
			Parameter::color("color", "Color", 0.93f, 0.9f, 0.87f),
			Parameter::number("shine", "Shine", 0.15f, 0.0f, 1.0f, 0.005f).describe("How much it reflects. 1 is a mirror."),
		} },
		{ "fog", "Haze", "Makes everything fade the further away it is.", {
			Parameter::number("amount", "Amount", 0.0f, 0.0f, 1000.0f, 0.05f).describe("How thick it is. With 1, about two thirds are left of something 40 away."),
			Parameter::color("color", "Color", 0.78f, 0.82f, 0.88f),
			Parameter::number("height", "Height", 0.0f, 0.0f, 100000.0f).describe("How high it reaches from the ground. It gets thinner on the way up. 0 is everywhere."),
		} },
		{ "camera", "Camera", "Drag the picture to look around.", {
			Parameter::number("focal", "Focal length", 1.0f, 0.1f, 20.0f).describe("Higher values zoom in without moving closer."),
			Parameter::angle("turn", "Turn", 0.0f).describe("Goes around what you look at. Let it move to see all sides."),
			Parameter::number("exposure", "Brightness", 1.0f, 0.0f, 10.0f).describe("2 makes the whole picture twice as bright."),
		} },
		{ "quality", "Quality", "What a better picture is worth to you in time.", {
			Parameter::whole("samples", "Samples", 256, 1, 10000).describe("More of them make a smoother picture."),
			Parameter::whole("bounces", "Bounces", 12, 1, 100).describe("How often light can bounce off things. Glass and mirrors need the most."),
			Parameter::whole("steps", "Steps", 160, 1, 1000).describe("Raise it if edges have holes or halos."),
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

#pragma once
#include <cmath>
#include "GUI/Nodes/Node.h"

enum class TransformationType
{
	TRANSLATION,
	ROTATION_X,
	ROTATION_Y,
	ROTATION_Z,
	SCALE
};

class TransformNode : public Node {
public:
	TransformationType m_TransformationType;

	TransformNode(TransformationType p_type, const std::string& p_nodeName) : m_TransformationType(p_type)
	{
		m_nodeName = p_nodeName;
		m_inputPins = { "Input" };
		m_outputPins = { "Output" };
		m_titleColor = imgui_colors::TRANFSFORM;
	}

	bool checkIfTransform() const override { return true; }
};

class TranslationNode : public TransformNode {
public:
	TranslationNode() : TransformNode(TransformationType::TRANSLATION, node_name::TRANSLATION_NODE)
	{
		addFloat3("Translation", 0.0f, 0.0f, 0.0f);
	}
};

class RotationNode : public TransformNode {
public:
	RotationNode(TransformationType p_type, const std::string& p_nodeName) : TransformNode(p_type, p_nodeName)
	{
		addFloat("Theta", 0.0f, 1.0f);
	}

	// The shader gets the cosine and sine, so that it doesn't have to work them out for every pixel.
	std::vector<Uniform> getUniforms() const override
	{
		const float l_radians = m_floats[0].m_value * 3.14159265f / 180.0f;
		return { Uniform(getUniformName(m_floats[0].m_label), std::cos(l_radians), std::sin(l_radians)) };
	}
};

class RotationNodeX : public RotationNode {
public:
	RotationNodeX() : RotationNode(TransformationType::ROTATION_X, node_name::ROTATIONX_NODE) {}
};

class RotationNodeY : public RotationNode {
public:
	RotationNodeY() : RotationNode(TransformationType::ROTATION_Y, node_name::ROTATIONY_NODE) {}
};

class RotationNodeZ : public RotationNode {
public:
	RotationNodeZ() : RotationNode(TransformationType::ROTATION_Z, node_name::ROTATIONZ_NODE) {}
};

class ScaleNode : public TransformNode {
public:
	ScaleNode() : TransformNode(TransformationType::SCALE, node_name::SCALING_NODE)
	{
		addFloat("Scale Factor", 1.0f);
	}

	// Nothing can be drawn at size 0, and dividing by it would ruin the picture.
	std::vector<Uniform> getUniforms() const override
	{
		const float l_factor = m_floats[0].m_value;
		return { Uniform(getUniformName(m_floats[0].m_label), std::fabs(l_factor) < 0.001f ? 0.001f : l_factor) };
	}
};

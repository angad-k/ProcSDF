#pragma once
#include <string>
#include <vector>
#include "ImGUI/imgui.h"
#include "Common/parameter.h"
#include "Scene/NodeType.h"

// The size of a node in the editor. Ones with many inputs are higher.
const float NODE_WIDTH = 160.0f;
const float NODE_HEIGHT = 56.0f;
// How many bytes the text of a node can have. Everything but plain Latin letters needs more than one for each.
const size_t NODE_TEXT_LIMIT = 1000;
// Distances between nodes that were arranged automatically.
const float COLUMN_WIDTH = 192.0f;
const float ROW_HEIGHT = 78.0f;

struct Node
{
	// The scene hands these out.
	int m_ID = -1;
	NodeTypePointer m_type;
	std::vector<Parameter> m_parameters;
	// What is wired into each input, or nullptr. Use the functions of Scene to change these.
	std::vector<Node*> m_inputs;
	// Which material it has, if it is an object.
	int m_materialID = 0;
	// What it says, if its type has a text.
	std::string m_text = "Hello";
	// Where its top left corner is in the editor.
	ImVec2 m_position = ImVec2(0.0f, 0.0f);

	explicit Node(const NodeTypePointer& p_type)
		: m_type(p_type), m_parameters(p_type->m_parameters), m_inputs(p_type->m_inputs.size(), nullptr) {}

	bool is(NodeKind p_kind) const
	{
		return m_type->m_kind == p_kind;
	}
	// Uses other code. What people have set and wired stays the same.
	void changeType(const NodeTypePointer& p_type);
	// Name that is unique in the scene, for instance Sphere_3.
	std::string getVariableName() const;
	std::string getUniformName(const Parameter& p_parameter) const;
	// The uniform that says where the text is in the TextAtlas.
	std::string getTextUniformName() const;
	// Everything about it that the shader needs to know, as it is right now.
	std::vector<Uniform> getUniforms() const;
};

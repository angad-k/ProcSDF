#pragma once
#include <string>
#include <vector>
#include "Common/constant.h"
#include "Common/parameter.h"

class Node {
protected:
	void drawStartNode();
	void drawEndNode();
	void drawNodeContents();

	void addFloat(const std::string& p_label, float p_default, float p_speed = 0.01f, float p_min = 0.0f, float p_max = 0.0f);
	void addFloat3(const std::string& p_label, float p_x, float p_y, float p_z);

public:
	// The node graph hands out the IDs. Pins have their own, from the same range as the nodes.
	int m_ID = -1;
	std::string m_nodeName;
	int m_titleColor = imgui_colors::BLUE;

	std::vector <std::string> m_inputPins;
	std::vector <int> m_inputIDs;
	std::vector <std::string> m_outputPins;
	std::vector <int> m_outputIDs;

	std::vector <Float3Parameter> m_float3s;
	std::vector <FloatParameter> m_floats;

	// Where the node is in the editor. Set m_needsPlacing after changing it to make the editor move the node.
	ImVec2 m_position = ImVec2(0.0f, 0.0f);
	bool m_needsPlacing = true;

	virtual ~Node() = default;
	virtual void draw();

	// Name that is unique in the graph, for instance Sphere_3.
	std::string getVariableName() const;
	std::string getUniformName(const std::string& p_label) const;
	virtual std::vector<Uniform> getUniforms() const;

	virtual bool checkIfTransform() const { return false; }
	virtual bool checkIfOperation() const { return false; }
	virtual bool checkIfPrimitive() const { return false; }
	virtual bool checkIfObject() const { return false; }
	virtual bool checkIfFinal() const { return false; }
	virtual bool checkIfCustom() const { return false; }
};

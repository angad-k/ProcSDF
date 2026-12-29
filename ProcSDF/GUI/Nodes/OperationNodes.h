#pragma once
#include "GUI/Nodes/Node.h"

class OperationNode : public Node {
public:
	OperationNode()
	{
		m_titleColor = imgui_colors::OPERATION;
		m_outputPins = { "Output" };
	}

	bool checkIfOperation() const override { return true; }
};

class IntersectionNode : public OperationNode {
public:
	IntersectionNode()
	{
		m_nodeName = node_name::INTERSECTION_NODE;
		m_inputPins = { "Input 1", "Input 2" };
	}
};

class UnionNode : public OperationNode {
public:
	UnionNode()
	{
		m_nodeName = node_name::UNION_NODE;
		m_inputPins = { "Input 1", "Input 2" };
	}
};

// Input 1 with input 2 cut out of it.
class SubtractionNode : public OperationNode {
public:
	SubtractionNode()
	{
		m_nodeName = node_name::SUBTRACTION_NODE;
		m_inputPins = { "Input 1", "Input 2" };
	}
};

class RoundNode : public OperationNode {
public:
	RoundNode()
	{
		m_nodeName = node_name::ROUND_NODE;
		m_inputPins = { "Input" };
		addFloat("radius", 0.1f);
	}
};

class OnionNode : public OperationNode {
public:
	OnionNode()
	{
		m_nodeName = node_name::ONION_NODE;
		m_inputPins = { "Input" };
		addFloat("thickness", 0.1f);
	}
};

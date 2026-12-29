#pragma once
#include "GUI/Nodes/Node.h"

class FinalNode : public Node {
public:
	FinalNode()
	{
		m_nodeName = node_name::FINAL_NODE;
		m_inputPins = { "Final Output" };
		m_titleColor = imgui_colors::FINAL;
	}

	bool checkIfFinal() const override { return true; }
};

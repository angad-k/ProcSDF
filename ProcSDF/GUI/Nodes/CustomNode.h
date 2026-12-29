#pragma once
#include "Common/custom.h"
#include "GUI/Nodes/Node.h"

class CustomNode : public Node {
	custom::Header m_header;
public:
	CustomNode(const std::string& p_fileContent);

	bool checkIfTransform() const override { return m_header.type == "transform"; }
	bool checkIfOperation() const override { return m_header.type == "operation"; }
	bool checkIfPrimitive() const override { return m_header.type == "primitive"; }
	bool checkIfCustom() const override { return true; }
};

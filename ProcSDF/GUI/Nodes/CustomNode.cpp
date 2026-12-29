#include "GUI/Nodes/CustomNode.h"

CustomNode::CustomNode(const std::string& p_fileContent) : m_header(custom::parseHeader(p_fileContent))
{
	m_nodeName = m_header.name;
	m_titleColor = imgui_colors::CUSTOM_NODE;
	m_inputPins = m_header.inputPins;
	if (checkIfTransform() && m_inputPins.empty())
	{
		m_inputPins = { "Input" };
	}
	m_outputPins = { "Output" };
	// Not 0, because most shapes would be invisible with that.
	for (const std::string& l_label : m_header.vec3Params)
	{
		addFloat3(l_label, 1.0f, 1.0f, 1.0f);
	}
	for (const std::string& l_label : m_header.floatParams)
	{
		addFloat(l_label, 1.0f);
	}
}

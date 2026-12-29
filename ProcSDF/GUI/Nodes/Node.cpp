#include "GUI/Nodes/Node.h"
#include "ImGUI/imnodes.h"
#include "GUI/GuiUtilities.h"
#include "Rendering/ShaderGenerator.h"

void Node::addFloat(const std::string& p_label, float p_default, float p_speed, float p_min, float p_max)
{
	m_floats.push_back({ p_label, p_default, p_speed, p_min, p_max });
}

void Node::addFloat3(const std::string& p_label, float p_x, float p_y, float p_z)
{
	m_float3s.push_back({ p_label, { p_x, p_y, p_z } });
}

std::string Node::getVariableName() const
{
	return ShaderGenerator::toIdentifier(m_nodeName + "_" + std::to_string(m_ID));
}

std::string Node::getUniformName(const std::string& p_label) const
{
	return ShaderGenerator::toIdentifier("u_" + getVariableName() + "_" + p_label);
}

std::vector<Uniform> Node::getUniforms() const
{
	std::vector<Uniform> l_uniforms;
	for (const Float3Parameter& l_float3 : m_float3s)
	{
		l_uniforms.push_back(Uniform(getUniformName(l_float3.m_label), l_float3.m_value));
	}
	for (const FloatParameter& l_float : m_floats)
	{
		l_uniforms.push_back(Uniform(getUniformName(l_float.m_label), l_float.m_value));
	}
	return l_uniforms;
}

void Node::draw()
{
	drawStartNode();
	drawNodeContents();
	drawEndNode();
}

void Node::drawStartNode()
{
	ImNodes::PushColorStyle(ImNodesCol_TitleBar, m_titleColor);

	ImNodes::BeginNode(m_ID);
	ImGui::BeginGroup();

	ImNodes::BeginNodeTitleBar();
	ImGui::TextUnformatted(m_nodeName.c_str());
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
	{
		ImGui::SetTooltip("%s", getVariableName().c_str());
	}
	ImNodes::EndNodeTitleBar();
}

void Node::drawEndNode()
{
	ImGui::EndGroup();
	ImNodes::EndNode();
	ImNodes::PopColorStyle();
}

void Node::drawNodeContents()
{
	for (size_t i = 0; i < m_inputPins.size(); i++)
	{
		ImNodes::BeginInputAttribute(m_inputIDs[i]);
		ImGui::TextUnformatted(m_inputPins[i].c_str());
		ImNodes::EndInputAttribute();
	}

	for (size_t i = 0; i < m_outputPins.size(); i++)
	{
		ImNodes::BeginOutputAttribute(m_outputIDs[i]);
		ImGui::TextUnformatted(m_outputPins[i].c_str());
		ImNodes::EndOutputAttribute();
	}

	ImGui::PushItemWidth(80);

	for (Float3Parameter& l_float3 : m_float3s)
	{
		GUI_Utilities::horizontalSeperator(15);
		ImGui::TextUnformatted(l_float3.m_label.c_str());
		ImGui::PushID(&l_float3);
		ImGui::DragFloat("x", &l_float3.m_value[0], 0.01f);
		ImGui::DragFloat("y", &l_float3.m_value[1], 0.01f);
		ImGui::DragFloat("z", &l_float3.m_value[2], 0.01f);
		ImGui::PopID();
	}

	if (!m_floats.empty())
	{
		GUI_Utilities::horizontalSeperator(15);
	}
	for (FloatParameter& l_float : m_floats)
	{
		ImGui::TextUnformatted(l_float.m_label.c_str());
		ImGui::PushID(&l_float);
		ImGui::DragFloat("##value", &l_float.m_value, l_float.m_speed, l_float.m_min, l_float.m_max);
		ImGui::PopID();
	}

	ImGui::PopItemWidth();
}

#pragma once
#include "GUI/Nodes/Node.h"
#include "GUI/NodeGraph.h"
#include "Rendering/Materials/Material.h"

class ObjectNode : public Node {
	int m_materialID = 0;
public:
	ObjectNode()
	{
		m_nodeName = node_name::OBJECT_NODE;
		m_inputPins = { "Input" };
		m_outputPins = { "Final Output" };
		m_titleColor = imgui_colors::OBJECT;
	}

	bool checkIfObject() const override { return true; }

	int getMaterialID() const
	{
		return m_materialID;
	}

	void setMaterialID(int p_ID)
	{
		m_materialID = p_ID;
	}

	void draw() override
	{
		drawStartNode();
		drawNodeContents();

		NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
		ImGui::PushItemWidth(100);
		if (ImGui::BeginCombo("Material", l_nodeGraph->getMaterial(m_materialID)->getName().c_str()))
		{
			for (Material* l_material : l_nodeGraph->getMaterials())
			{
				const bool l_isSelected = m_materialID == l_material->getID();
				ImGui::PushID(l_material->getID());
				if (ImGui::Selectable(l_material->getName().c_str(), l_isSelected) && !l_isSelected)
				{
					m_materialID = l_material->getID();
					l_nodeGraph->informModification();
				}
				if (l_isSelected)
				{
					ImGui::SetItemDefaultFocus();
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		ImGui::PopItemWidth();
		drawEndNode();
	}
};

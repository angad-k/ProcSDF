#include "GUI/Inspector.h"
#include "ImGUI/imgui.h"
#include "Common/os.h"
#include "GUI/GUI.h"
#include "GUI/NodeEditor.h"
#include "GUI/ParameterEditor.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

Inspector* Inspector::s_inspector = nullptr;

void Inspector::draw()
{
	Scene* l_scene = Scene::getSingleton();
	const std::vector<int> l_selection = NodeEditor::getSingleton()->getSelection();
	Node* l_node = l_selection.size() == 1 ? l_scene->getNode(l_selection[0]) : nullptr;
	if (l_node && ImGui::CollapsingHeader("Node", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::PushID(l_node->m_ID);
		ParameterEditor::draw(l_node->m_parameters, l_node->m_type->m_parameters);
		if (l_node->is(NodeKind::OBJECT) && ImGui::BeginCombo("Material", l_scene->getMaterial(l_node->m_materialID)->m_name.c_str()))
		{
			for (const Material* l_material : l_scene->m_materials)
			{
				ImGui::PushID(l_material->m_ID);
				if (ImGui::Selectable(l_material->m_name.c_str(), l_material->m_ID == l_node->m_materialID))
				{
					l_node->m_materialID = l_material->m_ID;
					l_scene->markChanged();
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		ImGui::PopID();
	}
	for (size_t i = 0; i < l_scene->m_settings.size(); i++)
	{
		SettingGroup& l_group = l_scene->m_settings[i];
		if (ImGui::CollapsingHeader(l_group.m_label.c_str()))
		{
			ImGui::PushID(l_group.m_key.c_str());
			ParameterEditor::draw(l_group.m_parameters, getDefaultSettings()[i].m_parameters, !l_group.m_isAdvanced);
			ImGui::PopID();
		}
	}
	if (ImGui::CollapsingHeader("Materials"))
	{
		int l_deletedID = -1;
		for (Material* l_material : l_scene->m_materials)
		{
			ImGui::PushID(l_material->m_ID);
			if (ImGui::TreeNode("material", "%s", l_material->m_name.c_str()))
			{
				ParameterEditor::draw(l_material->m_parameters, l_material->m_type->m_parameters);
				if (ImGui::Button("Delete"))
				{
					l_deletedID = l_material->m_ID;
				}
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		l_scene->deleteMaterial(l_deletedID);
		for (const MaterialTypePointer& l_type : getMaterialTypes())
		{
			if (ImGui::Button(("Add " + l_type->m_label).c_str()))
			{
				l_scene->addMaterial(l_type);
			}
		}
		for (const auto& l_custom : l_scene->m_customMaterials)
		{
			if (ImGui::Button(("Add " + l_custom.first).c_str()))
			{
				l_scene->addMaterial(makeCustomMaterialType(l_custom.second));
				break;
			}
		}
	}
	if (ImGui::CollapsingHeader("Files"))
	{
		if (ImGui::Button("Export picture"))
		{
			Renderer::getSingleton()->exportPicture(1200, 800);
		}
		if (ImGui::Button("Open GLSL"))
		{
			OS::openFile(file_extension::GLSL, openCode);
		}
	}
}

void Inspector::openCode(const std::string& p_fileName, const std::string& p_code)
{
	Scene* l_scene = Scene::getSingleton();
	if (const NodeTypePointer l_type = l_scene->addCustomNode(p_code))
	{
		NodeEditor::getSingleton()->addNode(l_type);
	}
	else if (const MaterialTypePointer l_materialType = l_scene->addCustomMaterial(p_code))
	{
		l_scene->addMaterial(l_materialType);
	}
	else
	{
		GUI::getSingleton()->notify(p_fileName + " needs a line like // name Octahedron, and nodes also one like // type primitive", true);
	}
}

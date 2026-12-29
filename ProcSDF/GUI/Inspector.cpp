#include "GUI/Inspector.h"
#include "Common/constant.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "GUI/GUI.h"
#include "GUI/GuiUtilities.h"
#include "GUI/NodeEditor.h"
#include "GUI/NodeGraph.h"
#include "GUI/Nodes/CustomNode.h"
#include "GUI/Nodes/NodeTypes.h"
#include "Rendering/Materials/CustomMaterial.h"
#include "Rendering/Materials/Dielectric.h"
#include "Rendering/Materials/Diffuse.h"
#include "Rendering/Materials/Light.h"
#include "Rendering/Materials/Metal.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"

static const float BUTTON_WIDTH = 150.0f;

void Inspector::draw()
{
	static const std::pair<Tab, const char*> s_tabs[] = {
		{ Tab::WORLD_SETTINGS, "World Settings" },
		{ Tab::RENDERING_SETTINGS, "Rendering Settings" },
		{ Tab::NODEGRAPH_SETTINGS, "Node graph settings" },
		{ Tab::MATERIAL_SETTINGS, "Material settings" },
	};

	const Tab l_oldTab = m_openedTab;
	const ImVec2 l_buttonSize = ImVec2((ImGui::GetContentRegionAvail().x - 16.0f) / 4, 20.0f);
	ImGui::Dummy(ImVec2(0.0f, 0.0f));
	for (const auto& l_tab : s_tabs)
	{
		if (l_tab.first != Tab::WORLD_SETTINGS)
		{
			ImGui::SameLine();
		}
		const bool l_isOpen = l_tab.first == l_oldTab;
		if (l_isOpen)
		{
			ImGui::BeginDisabled();
			GUI::getSingleton()->pushMediumFont();
		}
		if (ImGui::Button(l_tab.second, l_buttonSize))
		{
			m_openedTab = l_tab.first;
		}
		if (l_isOpen)
		{
			ImGui::PopFont();
			ImGui::EndDisabled();
		}
	}
	ImGui::Dummy(ImVec2(0.0f, 0.0f));

	switch (m_openedTab)
	{
	case Tab::WORLD_SETTINGS:
		drawWorldSettings();
		break;
	case Tab::RENDERING_SETTINGS:
		drawRenderingSettings();
		break;
	case Tab::NODEGRAPH_SETTINGS:
		drawNodeGraphSettings();
		break;
	case Tab::MATERIAL_SETTINGS:
		drawMaterialSettings();
		break;
	}
}

void Inspector::drawWorldSettings()
{
	RenderSettings& l_settings = Renderer::getSingleton()->m_settings;
	ImGui::DragFloat3("Camera Origin", l_settings.m_camera.m_origin, 0.05f);
	ImGui::DragFloat("Focal Length", &l_settings.m_camera.m_focalLength, 0.01f, 0.1f, 20.0f);
	if (ImGui::Button("Reset view"))
	{
		l_settings.m_camera = ProjectSaver::getSavedCamera();
	}
	ImGui::Separator();
	ImGui::ColorEdit3("Horizon Top Color", l_settings.m_horizonTopColor);
	ImGui::ColorEdit3("Horizon Bottom Color", l_settings.m_horizonBottomColor);
}

void Inspector::drawRenderingSettings()
{
	Renderer* l_renderer = Renderer::getSingleton();
	RenderSettings& l_settings = l_renderer->m_settings;
	if (ImGui::TreeNode("Rendering parameters"))
	{
		ImGui::Indent();
		for (int i = 0; i < RenderSettings::VALUE_COUNT; i++)
		{
			ImGui::DragInt(RenderSettings::VALUE_LABELS[i], &l_settings.m_values[i], 1.0f, 1, RenderSettings::VALUE_LIMITS[i], "%d", ImGuiSliderFlags_AlwaysClamp);
		}
		ImGui::Checkbox("Render continuously", &l_renderer->m_renderContinuously);
		ImGui::Unindent();
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("Debug Settings"))
	{
		ImGui::Indent();
		ImGui::Checkbox(RenderSettings::DEBUG_LABELS[0], &l_settings.m_debugValues[0]);
		ImGui::BeginDisabled(!l_settings.m_debugValues[0]);
		for (int i = 1; i < RenderSettings::DEBUG_COUNT; i++)
		{
			const std::string l_label = RenderSettings::DEBUG_LABELS[i];
			ImGui::Checkbox(l_label.c_str(), &l_settings.m_debugValues[i]);
			ImGui::ColorEdit3((l_label + "_COL").c_str(), l_settings.m_debugColors[i - 1]);
		}
		ImGui::Checkbox("Print Shader Code", &ShaderGenerator::getSingleton()->m_print_shader);
		ImGui::EndDisabled();
		ImGui::Unindent();
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("Image Export"))
	{
		ImGui::Indent();
		ImGui::DragInt2("Render Size", m_renderSize, 1.0f, 1, 8192, "%d", ImGuiSliderFlags_AlwaysClamp);
		ImGui::BeginDisabled(l_renderer->isExporting());
		if (ImGui::Button("Export"))
		{
			l_renderer->startExport(m_renderSize[0], m_renderSize[1]);
		}
		ImGui::EndDisabled();
		ImGui::Unindent();
		ImGui::TreePop();
	}
}

void Inspector::drawMaterialSettings()
{
	NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	int l_deletedID = -1;
	for (Material* l_material : l_nodeGraph->getMaterials())
	{
		ImGui::PushID(l_material->getID());
		if (l_material->draw(l_nodeGraph->getMaterials().size() > 1))
		{
			l_deletedID = l_material->getID();
		}
		ImGui::PopID();
	}
	if (l_deletedID >= 0)
	{
		l_nodeGraph->deleteMaterial(l_deletedID);
	}

	if (ImGui::Button("Add Diffuse Material"))
	{
		l_nodeGraph->addMaterial(new Diffuse());
	}
	if (ImGui::Button("Add Metal Material"))
	{
		l_nodeGraph->addMaterial(new Metal());
	}
	if (ImGui::Button("Add Dielectric Material"))
	{
		l_nodeGraph->addMaterial(new Dielectric());
	}
	if (ImGui::Button("Add Light(Emissive) Material"))
	{
		l_nodeGraph->addMaterial(new Light());
	}
	ImGui::Separator();
	if (ImGui::Button("Add custom material"))
	{
		OS::openFile(file_extension::GLSL, addCustomMaterial);
	}
	if (ImGui::TreeNode("Add Custom Materials"))
	{
		ImGui::Indent();
		GUI::getSingleton()->pushMediumFont();
		for (const auto& l_custom : l_nodeGraph->m_customMaterials)
		{
			if (ImGui::Button(l_custom.first.c_str()))
			{
				l_nodeGraph->addMaterial(new CustomMaterial(l_custom.second));
			}
		}
		ImGui::PopFont();
		ImGui::Unindent();
		ImGui::TreePop();
	}
}

void Inspector::addCustomNode(const std::string& p_fileName, const std::string& p_code)
{
	const std::string l_name = NodeGraph::getSingleton()->addCustomNode(p_code);
	if (l_name.empty())
	{
		GUI::getSingleton()->notify(p_fileName + " needs lines like: // type primitive and // name Octahedron", true);
		return;
	}
	GUI::getSingleton()->notify("Added " + l_name + ". It is under Custom Nodes in the node graph settings.");
}

void Inspector::addCustomMaterial(const std::string& p_fileName, const std::string& p_code)
{
	const std::string l_name = NodeGraph::getSingleton()->addCustomMaterial(p_code);
	if (l_name.empty())
	{
		GUI::getSingleton()->notify(p_fileName + " needs a line like: // name Checkerboard", true);
		return;
	}
	GUI::getSingleton()->notify("Added " + l_name + ". It is under Add Custom Materials in the material settings.");
}

void Inspector::addNode(Node* p_node)
{
	NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	p_node->m_position = NodeEditor::getSingleton()->findFreeSpot();
	l_nodeGraph->addNode(p_node);
	if (p_node->checkIfObject())
	{
		l_nodeGraph->addLink(p_node->m_outputIDs[0], l_nodeGraph->m_finalNode->m_inputIDs[0]);
	}
}

void Inspector::drawNodeButtons(const char* p_group, int p_color, const std::vector<std::pair<const char*, std::string>>& p_buttons)
{
	if (!ImGui::TreeNode(p_group))
	{
		return;
	}
	ImGui::Indent();
	GUI::getSingleton()->pushMediumFont();
	ImGui::PushStyleColor(ImGuiCol_Button, p_color);
	for (size_t i = 0; i < p_buttons.size(); i++)
	{
		if (i > 0)
		{
			GUI_Utilities::appendToSameLineIfApplicable(BUTTON_WIDTH);
		}
		if (ImGui::Button(p_buttons[i].first))
		{
			addNode(createNode(p_buttons[i].second));
		}
	}
	ImGui::PopStyleColor();
	ImGui::PopFont();
	ImGui::Unindent();
	ImGui::TreePop();
}

void Inspector::drawNodeGraphSettings()
{
	if (ImGui::Button("Add custom node"))
	{
		OS::openFile(file_extension::GLSL, addCustomNode);
	}
	ImGui::Separator();
	if (ImGui::TreeNode("Add nodes"))
	{
		ImGui::Indent();

		drawNodeButtons("Primitives", imgui_colors::PRIMITIVE, {
			{ "Sphere", node_name::SPHERE_NODE },
			{ "Box", node_name::BOX_NODE },
			{ "Torus", node_name::TORUS_NODE },
			{ "Box Frame", node_name::BOX_FRAME_NODE },
			{ "Round Box", node_name::ROUND_BOX_NODE },
			{ "Cone", node_name::CONE_NODE },
			{ "Capsule", node_name::CAPSULE_NODE },
			{ "Cylinder", node_name::CYLINDER_NODE },
		});
		drawNodeButtons("Operations", imgui_colors::OPERATION, {
			{ "Intersection", node_name::INTERSECTION_NODE },
			{ "Union", node_name::UNION_NODE },
			{ "Subtraction", node_name::SUBTRACTION_NODE },
			{ "Round", node_name::ROUND_NODE },
			{ "Onion", node_name::ONION_NODE },
		});
		drawNodeButtons("Object", imgui_colors::OBJECT, {
			{ "Object", node_name::OBJECT_NODE },
		});
		drawNodeButtons("Transform", imgui_colors::TRANFSFORM, {
			{ "Translation", node_name::TRANSLATION_NODE },
			{ "Rotation Around X-Axis", node_name::ROTATIONX_NODE },
			{ "Rotation Around Y-Axis", node_name::ROTATIONY_NODE },
			{ "Rotation Around Z-Axis", node_name::ROTATIONZ_NODE },
			{ "Scale", node_name::SCALING_NODE },
		});

		if (ImGui::TreeNode("Custom Nodes"))
		{
			ImGui::Indent();
			GUI::getSingleton()->pushMediumFont();
			ImGui::PushStyleColor(ImGuiCol_Button, imgui_colors::CUSTOM_NODE);
			bool l_isFirst = true;
			for (const auto& l_custom : NodeGraph::getSingleton()->m_customNodes)
			{
				if (!l_isFirst)
				{
					GUI_Utilities::appendToSameLineIfApplicable(BUTTON_WIDTH);
				}
				l_isFirst = false;
				if (ImGui::Button(l_custom.first.c_str()))
				{
					addNode(new CustomNode(l_custom.second));
				}
			}
			ImGui::PopStyleColor();
			ImGui::PopFont();
			ImGui::Unindent();
			ImGui::TreePop();
		}

		ImGui::Unindent();
		ImGui::TreePop();
	}
}

#include "GUI/NodeEditor.h"
#include <algorithm>
#include <cmath>
#include "ImGUI/imnodes.h"
#include "Common/Examples.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "Common/ShareLink.h"
#include "GUI/GUI.h"
#include "GUI/Theme.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
#include "Scene/Scene.h"

NodeEditor* NodeEditor::s_nodeEditor = nullptr;

// Every node has this many IDs: one for itself, one for its output and the rest for its inputs.
static const int IDS_PER_NODE = 16;

static ImU32 getColor(const Node& p_node)
{
	switch (p_node.m_type->m_kind)
	{
	case NodeKind::SHAPE: return IM_COL32(255, 50, 50, 255);
	case NodeKind::OPERATION: return IM_COL32(50, 50, 255, 255);
	case NodeKind::TRANSFORM: return IM_COL32(255, 115, 29, 255);
	default: return IM_COL32(160, 32, 240, 255);
	}
}

static void drawNode(const Node& p_node)
{
	const int l_ID = p_node.m_ID * IDS_PER_NODE;
	ImNodes::PushColorStyle(ImNodesCol_TitleBar, getColor(p_node));
	ImNodes::BeginNode(l_ID);
	ImNodes::BeginNodeTitleBar();
	ImGui::TextUnformatted(p_node.m_type->m_label.c_str());
	ImNodes::EndNodeTitleBar();
	for (size_t i = 0; i < p_node.m_inputs.size(); i++)
	{
		ImNodes::BeginInputAttribute(l_ID + 2 + (int)i);
		ImGui::TextUnformatted(p_node.m_type->m_inputs[i].c_str());
		ImNodes::EndInputAttribute();
	}
	if (!p_node.is(NodeKind::OBJECT))
	{
		ImNodes::BeginOutputAttribute(l_ID + 1);
		ImGui::TextUnformatted("Output");
		ImNodes::EndOutputAttribute();
	}
	ImNodes::EndNode();
	ImNodes::PopColorStyle();
}

void NodeEditor::draw()
{
	drawToolbar();
	drawStatus();

	Scene* l_scene = Scene::getSingleton();
	if (m_mustPlaceNodes)
	{
		m_mustPlaceNodes = false;
		for (const Node* l_node : l_scene->m_nodes)
		{
			ImNodes::SetNodeGridSpacePos(l_node->m_ID * IDS_PER_NODE, l_node->m_position);
		}
	}

	m_canvasSize = ImGui::GetContentRegionAvail();
	ImNodes::GetIO().LinkDetachWithModifierClick.Modifier = &ImGui::GetIO().KeyCtrl;
	ImNodes::BeginNodeEditor();
	for (const Node* l_node : l_scene->m_nodes)
	{
		drawNode(*l_node);
	}
	for (const Node* l_node : l_scene->m_nodes)
	{
		for (size_t i = 0; i < l_node->m_inputs.size(); i++)
		{
			if (l_node->m_inputs[i])
			{
				const int l_target = l_node->m_ID * IDS_PER_NODE + 2 + (int)i;
				ImNodes::Link(l_target, l_node->m_inputs[i]->m_ID * IDS_PER_NODE + 1, l_target);
			}
		}
	}
	ImNodes::EndNodeEditor();
	for (Node* l_node : l_scene->m_nodes)
	{
		l_node->m_position = ImNodes::GetNodeGridSpacePos(l_node->m_ID * IDS_PER_NODE);
	}

	int l_start, l_end;
	if (ImNodes::IsLinkCreated(&l_start, &l_end) && !l_scene->connect(
		l_scene->getNode(l_start / IDS_PER_NODE), l_scene->getNode(l_end / IDS_PER_NODE), l_end % IDS_PER_NODE - 2))
	{
		GUI::getSingleton()->notify("Those can't be connected.", true);
	}
	int l_link;
	if (ImNodes::IsLinkDestroyed(&l_link))
	{
		l_scene->disconnect(l_scene->getNode(l_link / IDS_PER_NODE), l_link % IDS_PER_NODE - 2);
	}
}

void NodeEditor::drawToolbar()
{
	if (theme::button("Open"))
	{
		ProjectSaver::openProject();
	}
	ImGui::SameLine();
	if (theme::button("Save"))
	{
		ProjectSaver::saveProject();
	}
	ImGui::SameLine();
	if (theme::button("Examples"))
	{
		ImGui::OpenPopup("Examples");
	}
	if (ImGui::BeginPopup("Examples"))
	{
		for (const Example& l_example : getExamples())
		{
			if (ImGui::Selectable(l_example.m_name))
			{
				ProjectSaver::load(ShareLink::unpack(l_example.m_packedScene));
			}
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (theme::button(ICON_SHARE_NETWORK "  Share", theme::Look::PRIMARY))
	{
		OS::shareScene(ShareLink::pack(ProjectSaver::save(true)));
	}
	ImGui::SameLine();
	if (theme::button("Add"))
	{
		ImGui::OpenPopup("Add");
	}
	if (theme::beginMenu("Add", 220.0f))
	{
		for (const NodeTypePointer& l_type : getNodeTypes())
		{
			if (theme::menuItem(theme::getIcon(*l_type), l_type->m_label, "", theme::getColor(*l_type)))
			{
				addNode(l_type);
			}
		}
		theme::endMenu();
	}
	ImGui::SameLine();
	if (theme::button("Delete"))
	{
		deleteSelection();
	}
}

void NodeEditor::drawStatus()
{
	const GUI* l_gui = GUI::getSingleton();
	const Renderer* l_renderer = Renderer::getSingleton();
	const std::string l_status = !l_gui->getNotification().empty() ? l_gui->getNotification()
		: l_renderer->isCompiling() ? "Compiling..."
		: !l_renderer->getShaderError().empty() ? l_renderer->getShaderError()
		: ShaderGenerator::getSingleton()->getWarning();
	ImGui::TextUnformatted(l_status.c_str());
}

void NodeEditor::addNode(const NodeTypePointer& p_type)
{
	Node* l_node = Scene::getSingleton()->addNode(p_type);
	l_node->m_position = findFreeSpot();
	ImNodes::SetNodeGridSpacePos(l_node->m_ID * IDS_PER_NODE, l_node->m_position);
}

std::vector<int> NodeEditor::getSelection() const
{
	std::vector<int> l_selection(ImNodes::NumSelectedNodes());
	if (!l_selection.empty())
	{
		ImNodes::GetSelectedNodes(l_selection.data());
	}
	for (int& l_ID : l_selection)
	{
		l_ID /= IDS_PER_NODE;
	}
	return l_selection;
}

void NodeEditor::deleteSelection()
{
	for (int l_ID : getSelection())
	{
		Scene::getSingleton()->deleteNode(l_ID);
	}
	ImNodes::ClearNodeSelection();
}

ImVec2 NodeEditor::findFreeSpot() const
{
	const ImVec2 l_panning = ImNodes::EditorContextGetPanning();
	ImVec2 l_spot(m_canvasSize.x * 0.4f - l_panning.x, m_canvasSize.y * 0.3f - l_panning.y);
	const std::vector<Node*>& l_nodes = Scene::getSingleton()->m_nodes;
	while (std::any_of(l_nodes.begin(), l_nodes.end(), [&](const Node* p_node) {
		return std::fabs(p_node->m_position.x - l_spot.x) < 20.0f && std::fabs(p_node->m_position.y - l_spot.y) < 20.0f;
	}))
	{
		l_spot.x += 30.0f;
		l_spot.y += 30.0f;
	}
	return l_spot;
}

void NodeEditor::reset()
{
	ImNodes::ClearLinkSelection();
	ImNodes::ClearNodeSelection();
	ImNodes::EditorContextResetPanning(ImVec2(20.0f, 20.0f));
	m_mustPlaceNodes = true;
}

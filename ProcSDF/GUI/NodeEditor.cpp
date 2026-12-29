#include "GUI/NodeEditor.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "ImGUI/imnodes.h"
#include "Common/constant.h"
#include "Common/Examples.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "Common/ShareLink.h"
#include "GUI/GUI.h"
#include "GUI/NodeGraph.h"
#include "Rendering/Renderer.h"
#include "Rendering/ShaderGenerator.h"
#ifndef __EMSCRIPTEN__
#include <GLFW/glfw3.h>
#endif

void NodeEditor::draw()
{
	ImGui::BeginChild("Nodes workspace");

	ImGui::Dummy(ImVec2(0, 0));
	ImGui::Dummy(ImVec2(0, 0));
	ImGui::SameLine();
	drawToolbar();

	ImNodes::GetStyle().Colors[ImNodesCol_GridBackground] = IM_COL32(13, 18, 31, 255);
	ImNodes::GetIO().LinkDetachWithModifierClick.Modifier = &ImGui::GetIO().KeyCtrl;

	NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	for (Node* l_node : l_nodeGraph->m_nodes)
	{
		if (l_node->m_needsPlacing)
		{
			ImNodes::SetNodeGridSpacePos(l_node->m_ID, l_node->m_position);
			l_node->m_needsPlacing = false;
		}
	}

	// ImNodes workspace starts from here.
	m_canvasSize = ImGui::GetContentRegionAvail();
	GUI::getSingleton()->pushMediumFont();
	ImNodes::BeginNodeEditor();
	for (Node* l_node : l_nodeGraph->m_nodes)
	{
		l_node->draw();
	}
	for (size_t i = 0; i < l_nodeGraph->m_links.size(); ++i)
	{
		ImNodes::Link((int)i, l_nodeGraph->m_links[i].first, l_nodeGraph->m_links[i].second);
	}
	ImNodes::MiniMap(0.2f, ImNodesMiniMapLocation_TopRight);
	ImNodes::EndNodeEditor();
	ImGui::PopFont();

	for (Node* l_node : l_nodeGraph->m_nodes)
	{
		l_node->m_position = ImNodes::GetNodeGridSpacePos(l_node->m_ID);
	}

	m_selectedNodes.resize(ImNodes::NumSelectedNodes());
	if (!m_selectedNodes.empty())
	{
		ImNodes::GetSelectedNodes(m_selectedNodes.data());
	}
	m_selectedLinks.resize(ImNodes::NumSelectedLinks());
	if (!m_selectedLinks.empty())
	{
		ImNodes::GetSelectedLinks(m_selectedLinks.data());
	}

	int l_startAttr;
	int l_endAttr;
	if (ImNodes::IsLinkCreated(&l_startAttr, &l_endAttr) && !l_nodeGraph->addLink(l_startAttr, l_endAttr))
	{
		GUI::getSingleton()->notify("Those can't be connected. Shapes go into an Object node, and objects into the Final node.", true);
	}

	// since we create links with identifier being its index, we can directly use it here.
	int l_linkID;
	if (ImNodes::IsLinkDestroyed(&l_linkID))
	{
		l_nodeGraph->deleteLink(l_linkID);
	}

	ImGui::EndChild();
}

void NodeEditor::drawToolbar()
{
	if (ImGui::Button("Load Project"))
	{
		ProjectSaver::openProject();
	}
	ImGui::SameLine();
	if (ImGui::Button("Save Project"))
	{
		ProjectSaver::saveProject();
	}
	ImGui::SameLine();
	if (ImGui::Button("Examples"))
	{
		ImGui::OpenPopup("Examples");
	}
	ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y));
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
	if (ImGui::Button("Share"))
	{
		OS::shareScene(ShareLink::pack(ProjectSaver::save(true)));
	}
	ImGui::SameLine();

	// Recompiling clears the dirty flag, so remember whether the colour was pushed.
	const bool l_highlightRecompile = NodeGraph::getSingleton()->isDirty();
	if (l_highlightRecompile)
	{
		ImGui::PushStyleColor(ImGuiCol_Button, imgui_colors::HIGHLIGHT);
	}
	if (ImGui::Button("Recompile"))
	{
		// Whatever it said, there might be an error to show now.
		GUI::getSingleton()->clearNotification();
		NodeGraph::getSingleton()->recompileNodeGraph();
	}
	if (l_highlightRecompile)
	{
		ImGui::PopStyleColor();
	}
	ImGui::SameLine();

	ImGui::BeginDisabled(m_selectedNodes.empty() && m_selectedLinks.empty());
	ImGui::PushStyleColor(ImGuiCol_Button, imgui_colors::RED);
	if (ImGui::Button("Delete selected nodes"))
	{
		deleteSelection();
	}
	ImGui::PopStyleColor();
	ImGui::EndDisabled();
	ImGui::SameLine();

	drawStatus();
	drawQuitButton();
}

// The most important thing there is to say about the scene, in whatever space the buttons leave.
void NodeEditor::drawStatus()
{
	const GUI* l_gui = GUI::getSingleton();
	const Renderer* l_renderer = Renderer::getSingleton();
	const ShaderGenerator* l_generator = ShaderGenerator::getSingleton();

	std::string l_status;
	int l_color = imgui_colors::ORANGE;
	if (!l_gui->getNotification().empty())
	{
		l_status = l_gui->getNotification();
		l_color = l_gui->isNotificationError() ? imgui_colors::RED : imgui_colors::GREEN;
	}
	else if (l_renderer->isExporting())
	{
		char l_text[64];
		snprintf(l_text, sizeof(l_text), "Exporting the picture, %d%%", (int)(l_renderer->getProgress() * 100.0f));
		l_status = l_text;
	}
	else if (l_renderer->isCompiling())
	{
		l_status = "Compiling...";
	}
	else if (NodeGraph::getSingleton()->isDirty())
	{
		l_status = "Node Graph modified, recompile for changes to take effect.";
	}
	else if (!l_generator->getError().empty())
	{
		l_status = l_generator->getError();
		l_color = imgui_colors::RED;
	}
	else if (!l_renderer->getShaderError().empty())
	{
		l_status = l_renderer->getShaderError();
		l_color = imgui_colors::RED;
	}
	else
	{
		l_status = l_generator->getWarning();
	}

	// The whole text is in the tooltip when it doesn't fit.
	ImGui::PushStyleColor(ImGuiCol_Text, l_color);
	ImGui::TextUnformatted(l_status.c_str());
	ImGui::PopStyleColor();
	if (ImGui::IsItemHovered() && !l_status.empty())
	{
		ImGui::PushTextWrapPos(500.0f);
		ImGui::SetTooltip("%s", l_status.c_str());
		ImGui::PopTextWrapPos();
	}
}

// Closing a browser tab doesn't need a button.
void NodeEditor::drawQuitButton()
{
#ifndef __EMSCRIPTEN__
	const ImGuiStyle& l_style = ImGui::GetStyle();
	const float l_widthNeeded = ImGui::CalcTextSize("Quit").x + l_style.FramePadding.x * 2.f;
	ImGui::SameLine();
	ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - l_widthNeeded);
	ImGui::PushStyleColor(ImGuiCol_Button, imgui_colors::RED);
	if (ImGui::Button("Quit"))
	{
		ImGui::OpenPopup("Confirmation");
	}
	ImGui::PopStyleColor();
	if (ImGui::BeginPopupModal("Confirmation", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {

		const char* l_question = "Are you sure you want to quit? Unsaved changes would be lost.";
		ImGui::TextUnformatted(l_question);

		ImGui::Dummy(ImVec2(0.0f, 5.0f));

		const float l_buttonsWidth = ImGui::CalcTextSize("Yes").x + l_style.FramePadding.x * 2.f + ImGui::CalcTextSize("No").x + 5.0f;
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::CalcTextSize(l_question).x - l_buttonsWidth);

		if (ImGui::Button("Yes"))
		{
			glfwSetWindowShouldClose(GUI::getSingleton()->getWindow(), GLFW_TRUE);
		}
		ImGui::SameLine();
		ImGui::Dummy(ImVec2(5.0f, 5.0f));
		ImGui::SameLine();
		if (ImGui::Button("No"))
		{
			ImGui::CloseCurrentPopup();
		}

		ImGui::EndPopup();
	}
#endif
}

void NodeEditor::deleteSelection()
{
	NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	// From the back, because the ones after a deleted link move up.
	std::sort(m_selectedLinks.rbegin(), m_selectedLinks.rend());
	for (int l_link : m_selectedLinks)
	{
		l_nodeGraph->deleteLink(l_link);
	}
	for (int l_nodeID : m_selectedNodes)
	{
		l_nodeGraph->deleteNode(l_nodeID);
	}
	ImNodes::ClearLinkSelection();
	ImNodes::ClearNodeSelection();
	m_selectedLinks.clear();
	m_selectedNodes.clear();
}

ImVec2 NodeEditor::findFreeSpot() const
{
	const ImVec2 l_panning = ImNodes::EditorContextGetPanning();
	ImVec2 l_spot(m_canvasSize.x * 0.4f - l_panning.x, m_canvasSize.y * 0.3f - l_panning.y);
	const std::vector<Node*>& l_nodes = NodeGraph::getSingleton()->m_nodes;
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
	ImNodes::EditorContextResetPanning(ImVec2(0.0f, 0.0f));
	m_selectedLinks.clear();
	m_selectedNodes.clear();
}

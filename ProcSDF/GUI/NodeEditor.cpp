#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/NodeEditor.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iterator>
#include "ImGUI/imgui_internal.h"
#include "Common/Clipboard.h"
#include "GUI/AddMenu.h"
#include "GUI/CodeEditor.h"
#include "GUI/GUI.h"
#include "GUI/ItemFinder.h"
#include "GUI/NodeActions.h"
#include "GUI/NodePainter.h"
#include "GUI/Theme.h"
#include "Rendering/ShaderGenerator.h"
#include "Scene/Scene.h"

static const float MINIMUM_ZOOM = 0.25f;
static const float MAXIMUM_ZOOM = 2.0f;
// Showing everything can go further, like a map.
static const float SMALLEST_MAP = 0.05f;
// A scene that would be smaller than this at first starts with the ends of its chains, at a size where icons and names can be
// seen.
static const float SMALLEST_START = 0.39f;
static const float START_ZOOM = 0.62f;
// Smaller movements of the mouse still count as a click.
static const float DRAG_THRESHOLD = 4.0f;
// How far away on the screen a pin attracts a wire.
static const float ATTRACTION = 32.0f;
// New nodes don't push the others out of view as long as all of them fit at this size.
static const float SMALLEST_OVERVIEW = 0.45f;

NodeEditor* NodeEditor::s_nodeEditor = nullptr;

static uint64_t getWireKey(int p_node, int p_input)
{
	return ((uint64_t)p_node << 32) | (uint32_t)p_input;
}

static ImVec2 roundPosition(const ImVec2& p_position)
{
	return ImVec2(std::round(p_position.x), std::round(p_position.y));
}

static bool contains(const std::vector<int>& p_IDs, int p_ID)
{
	return std::find(p_IDs.begin(), p_IDs.end(), p_ID) != p_IDs.end();
}

static std::vector<int> getAllIDs()
{
	std::vector<int> l_IDs;
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		l_IDs.push_back(l_node->m_ID);
	}
	return l_IDs;
}

static ImRect getBounds(const std::vector<int>& p_IDs)
{
	ImRect l_bounds(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
	for (int l_ID : p_IDs)
	{
		const Node* l_node = Scene::getSingleton()->getNode(l_ID);
		l_bounds.Add(l_node->m_position);
		l_bounds.Add(l_node->m_position + NodePainter::getSize(*l_node));
	}
	return l_bounds;
}

// THE VIEW

ImVec2 NodeEditor::toScreen(const ImVec2& p_position) const
{
	return m_corner + m_view.m_offset + p_position * m_view.m_zoom;
}

ImVec2 NodeEditor::toCanvas(const ImVec2& p_screenPosition) const
{
	return (p_screenPosition - m_corner - m_view.m_offset) / m_view.m_zoom;
}

ImVec2 NodeEditor::getPinPosition(const Pin& p_pin) const
{
	const Node& l_node = *Scene::getSingleton()->getNode(p_pin.m_node);
	const Appearance& l_appearance = m_appearances.at(p_pin.m_node);
	const ImVec2 l_middle = NodePainter::getSize(l_node) * 0.5f;
	const ImVec2 l_pin = p_pin.isInput() ? NodePainter::getInputPin(l_node, p_pin.m_input) : NodePainter::getOutputPin(l_node);
	return toScreen(l_appearance.m_position + l_middle + (l_pin - l_middle) * l_appearance.m_scale);
}

bool NodeEditor::isInView(const ImVec2& p_min, const ImVec2& p_max) const
{
	return ImRect(toScreen(p_min), toScreen(p_max)).Overlaps(ImRect(m_corner, m_corner + m_size));
}

// The part of a canvas where nodes should be. The buttons at the top and at the bottom need some space too.
static ImRect getSpace(const ImVec2& p_size)
{
	return ImRect(ImVec2(26.0f, 66.0f), ImMax(p_size - ImVec2(26.0f, 62.0f), ImVec2(27.0f, 67.0f)));
}

NodeEditor::View NodeEditor::getFittingView(const std::vector<int>& p_IDs) const
{
	const ImRect l_space = getSpace(m_size);
	View l_view;
	ImVec2 l_middle(0.0f, 0.0f);
	if (!p_IDs.empty())
	{
		const ImRect l_bounds = getBounds(p_IDs);
		l_view.m_zoom = ImClamp(std::min(l_space.GetWidth() / l_bounds.GetWidth(), l_space.GetHeight() / l_bounds.GetHeight()), SMALLEST_MAP, 1.0f);
		l_middle = l_bounds.GetCenter();
	}
	l_view.m_offset = roundPosition(l_space.GetCenter() - l_middle * l_view.m_zoom);
	return l_view;
}

void NodeEditor::startView()
{
	m_targetView = getFittingView(getAllIDs());
	m_isFitted = m_targetView.m_zoom >= SMALLEST_START;
	if (!m_isFitted)
	{
		const ImRect l_space = getSpace(m_size), l_bounds = getBounds(getAllIDs());
		const float l_height = l_bounds.GetHeight() * START_ZOOM;
		const float l_top = l_height < l_space.GetHeight() ? l_space.GetCenter().y - l_height * 0.5f : l_space.Min.y;
		m_targetView.m_zoom = START_ZOOM;
		m_targetView.m_offset = roundPosition(ImVec2(l_space.Max.x, l_top) - ImVec2(l_bounds.Max.x, l_bounds.Min.y) * START_ZOOM);
	}
	m_view = m_targetView;
}

void NodeEditor::keepViewOnResize(const ImVec2& p_newSize)
{
	// The nodes stay where they are when the divider moves, which is on the left.
	const ImVec2 l_change(p_newSize.x - m_size.x, (p_newSize.y - m_size.y) * 0.5f);
	m_size = p_newSize;
	if (m_isFitted)
	{
		m_targetView = getFittingView(getAllIDs());
		m_view = m_targetView;
		return;
	}
	m_view.m_offset = roundPosition(m_view.m_offset + l_change);
	m_targetView.m_offset = roundPosition(m_targetView.m_offset + l_change);
}

void NodeEditor::moveView()
{
	// All of these take the same share of their way per frame, so what is below the mouse stays there while zooming.
	theme::approach(m_view.m_offset.x, m_targetView.m_offset.x, 20.0f, 0.3f);
	theme::approach(m_view.m_offset.y, m_targetView.m_offset.y, 20.0f, 0.3f);
	theme::approach(m_view.m_zoom, m_targetView.m_zoom, 20.0f, 0.0005f);
}

void NodeEditor::zoomAt(const ImVec2& p_screenPosition, float p_factor)
{
	const ImVec2 l_position = toCanvas(p_screenPosition);
	const float l_old = m_targetView.m_zoom;
	float l_new = ImClamp(l_old * p_factor, std::min(l_old, MINIMUM_ZOOM), MAXIMUM_ZOOM);
	// Stops at the size where everything is sharpest.
	if ((l_old - 1.0f) * (l_new - 1.0f) < 0.0f)
	{
		l_new = 1.0f;
	}
	m_targetView.m_zoom = l_new;
	m_targetView.m_offset = roundPosition(p_screenPosition - m_corner - l_position * l_new);
	m_isFitted = false;
}

// Dragging something against an edge moves the canvas along.
void NodeEditor::panAtEdges()
{
	const float l_margin = 10.0f, l_limit = 70.0f;
	const ImVec2 l_mouse = ImGui::GetIO().MousePos - m_corner;
	const auto l_getPush = [&](float p_position, float p_size) {
		return p_position < l_margin ? std::min(l_margin - p_position, l_limit) : std::max(std::min(p_size - l_margin - p_position, 0.0f), -l_limit);
	};
	const ImVec2 l_push(l_getPush(l_mouse.x, m_size.x), l_getPush(l_mouse.y, m_size.y));
	if (l_push.x != 0.0f || l_push.y != 0.0f)
	{
		m_view.m_offset += l_push * (10.0f * std::min(ImGui::GetIO().DeltaTime, 0.05f));
		m_targetView = m_view;
		m_isFitted = false;
		theme::requestFrame();
	}
}

void NodeEditor::reveal(const std::vector<int>& p_IDs)
{
	const View l_all = getFittingView(getAllIDs());
	if (m_isFitted && l_all.m_zoom > SMALLEST_OVERVIEW)
	{
		m_targetView = l_all;
		return;
	}
	m_isFitted = false;
	const ImRect l_bounds = getBounds(p_IDs);
	const ImVec2 l_min = m_targetView.m_offset + l_bounds.Min * m_targetView.m_zoom, l_max = m_targetView.m_offset + l_bounds.Max * m_targetView.m_zoom;
	const ImRect l_space = getSpace(m_size);
	if (l_max.x - l_min.x > l_space.GetWidth() || l_max.y - l_min.y > l_space.GetHeight())
	{
		m_targetView = getFittingView(p_IDs);
		return;
	}
	const ImVec2 l_move = ImMax(l_space.Min - l_min, ImVec2(0.0f, 0.0f)) + ImMin(l_space.Max - l_max, ImVec2(0.0f, 0.0f));
	m_targetView.m_offset = roundPosition(m_targetView.m_offset + l_move);
}

void NodeEditor::showAll()
{
	m_isFitted = true;
	m_targetView = getFittingView(getAllIDs());
}

void NodeEditor::show(int p_ID)
{
	if (!Scene::getSingleton()->getNode(p_ID))
	{
		return;
	}
	CodeEditor::close();
	select({ p_ID });
	m_isFitted = false;
	m_targetView.m_zoom = std::max(m_targetView.m_zoom, 0.8f);
	m_targetView.m_offset = roundPosition(m_size * 0.5f - getBounds({ p_ID }).GetCenter() * m_targetView.m_zoom);
}

void NodeEditor::reset()
{
	m_selection.clear();
	m_selectedWire = Pin();
	m_appearances.clear();
	m_wires.clear();
	letGoOfWire();
	m_action = Action::NONE;
	m_isFitted = true;
	m_isNewScene = true;
	CodeEditor::reset();
}

// SELECTING

std::vector<int> NodeEditor::getSelection() const
{
	std::vector<int> l_selection;
	std::copy_if(m_selection.begin(), m_selection.end(), std::back_inserter(l_selection), [](int p_ID) { return Scene::getSingleton()->getNode(p_ID) != nullptr; });
	return l_selection;
}

void NodeEditor::select(const std::vector<int>& p_IDs)
{
	m_selection = p_IDs;
	m_selectedWire = Pin();
}

void NodeEditor::selectAll()
{
	select(getAllIDs());
}

bool NodeEditor::cancel()
{
	const Action l_action = m_action;
	m_action = Action::NONE;
	if (l_action == Action::WIRING)
	{
		letGoOfWire();
		return true;
	}
	if (l_action == Action::MOVING)
	{
		for (const auto& l_start : m_startPositions)
		{
			if (Node* l_node = Scene::getSingleton()->getNode(l_start.first))
			{
				l_node->m_position = l_start.second;
			}
		}
		m_guides.clear();
		m_insertion = Pin();
		return true;
	}
	const bool l_hasSelection = !getSelection().empty() || m_selectedWire.exists();
	select(l_action == Action::SELECTING ? m_oldSelection : std::vector<int>());
	return l_hasSelection;
}

// CHANGING THE SCENE

void NodeEditor::addNode(const NodeTypePointer& p_type)
{
	m_addPosition = findPositionForNew();
	handleChoice(p_type);
}

ImVec2 NodeEditor::findPositionForNew() const
{
	// Below everything that can be seen.
	float l_left = FLT_MAX, l_bottom = -FLT_MAX;
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		const ImVec2 l_end = l_node->m_position + NodePainter::getSize(*l_node);
		if (isInView(l_node->m_position, l_end))
		{
			l_left = std::min(l_left, l_node->m_position.x);
			l_bottom = std::max(l_bottom, l_end.y);
		}
	}
	return l_bottom > -FLT_MAX ? ImVec2(l_left, l_bottom + ROW_HEIGHT - NODE_HEIGHT)
		: roundPosition(toCanvas(m_corner + m_size * 0.5f) - ImVec2(COLUMN_WIDTH + NODE_WIDTH, NODE_HEIGHT) * 0.5f);
}

void NodeEditor::handleChoice(const NodeTypePointer& p_type)
{
	const NodeTypePointer l_type = CodeEditor::isTemplate(p_type) ? CodeEditor::startNode(p_type) : p_type;
	const std::vector<int> l_before = getAllIDs();
	int l_ID = -1;
	if (m_isWireWaiting)
	{
		l_ID = m_wireStart.isInput() ? NodeActions::addBefore(l_type, m_wireStart.m_node, m_wireStart.m_input, m_addPosition)
			: NodeActions::addBehind(l_type, m_wireStart.m_node, m_addPosition);
		letGoOfWire();
	}
	else if (m_insertion.exists())
	{
		l_ID = NodeActions::addBetween(l_type, m_insertion.m_node, m_insertion.m_input);
	}
	else
	{
		l_ID = NodeActions::add(l_type, getSelection(), roundPosition(m_addPosition));
	}
	m_insertion = Pin();
	select({ l_ID });

	// What came along, like an object, should be in view as well.
	std::vector<int> l_new = { l_ID };
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (!contains(l_before, l_node->m_ID)
			|| std::any_of(l_node->m_inputs.begin(), l_node->m_inputs.end(), [&](const Node* p_input) { return p_input && p_input->m_ID == l_ID; }))
		{
			l_new.push_back(l_node->m_ID);
		}
	}
	reveal(l_new);
	if (l_type != p_type)
	{
		CodeEditor::openNode(l_ID);
	}
}

void NodeEditor::deleteSelection()
{
	if (m_selectedWire.exists())
	{
		Scene::getSingleton()->disconnect(Scene::getSingleton()->getNode(m_selectedWire.m_node), m_selectedWire.m_input);
		m_selectedWire = Pin();
		return;
	}
	NodeActions::remove(getSelection());
	m_selection.clear();
}

void NodeEditor::duplicateSelection()
{
	const std::vector<int> l_copies = NodeActions::duplicate(getSelection());
	if (!l_copies.empty())
	{
		select(l_copies);
		reveal(l_copies);
	}
}

void NodeEditor::copySelection()
{
	const std::vector<int> l_selection = getSelection();
	if (!l_selection.empty())
	{
		m_clipboard = Clipboard::copy(l_selection);
		ImGui::SetClipboardText(m_clipboard.c_str());
	}
}

void NodeEditor::cutSelection()
{
	if (!getSelection().empty())
	{
		copySelection();
		deleteSelection();
	}
}

void NodeEditor::paste()
{
	const ImVec2 l_mouse = ImGui::GetIO().MousePos;
	const bool l_isMouseHere = ImRect(m_corner, m_corner + m_size).Contains(l_mouse);
	const ImVec2 l_middle = toCanvas(l_isMouseHere ? l_mouse : m_corner + m_size * 0.5f);
	// Nodes from another window are in the clipboard of the system. Not every browser lets us read that.
	const char* l_text = ImGui::GetClipboardText();
	std::vector<int> l_copies = NodeActions::paste(l_text ? l_text : "", l_middle);
	if (l_copies.empty())
	{
		l_copies = NodeActions::paste(m_clipboard, l_middle);
	}
	if (!l_copies.empty())
	{
		select(l_copies);
		reveal(l_copies);
	}
}

void NodeEditor::arrangeSelection()
{
	const std::vector<int> l_selection = getSelection();
	if (l_selection.size() > 1)
	{
		NodeActions::arrange(l_selection);
		reveal(l_selection);
		return;
	}
	NodeActions::arrange(getAllIDs());
	showAll();
}

// THE MOUSE

void NodeEditor::findHovered()
{
	m_hoveredNode = -1;
	m_hoveredPin = Pin();
	m_hoveredWire = Pin();
	if (!ImGui::IsItemHovered() || m_action == Action::PANNING || m_action == Action::SELECTING || m_action == Action::MOVING)
	{
		return;
	}
	const ImVec2 l_mouse = ImGui::GetIO().MousePos;
	const float l_reach = std::max(NodePainter::PIN_REACH * m_view.m_zoom, 7.0f);
	const std::vector<Node*>& l_nodes = Scene::getSingleton()->m_nodes;
	// The selected ones are on top, and otherwise the last ones.
	for (bool l_isSelected : { true, false })
	{
		for (auto l_entry = l_nodes.rbegin(); l_entry != l_nodes.rend(); ++l_entry)
		{
			const Node& l_node = **l_entry;
			const Appearance& l_appearance = m_appearances[l_node.m_ID];
			ImRect l_rect(toScreen(l_appearance.m_position), toScreen(l_appearance.m_position + l_appearance.m_size));
			const bool l_isInside = l_rect.Contains(l_mouse);
			l_rect.Expand(l_reach);
			if (l_appearance.m_isSelected != l_isSelected || !l_rect.Contains(l_mouse))
			{
				continue;
			}
			float l_closest = l_reach;
			for (int i = l_node.is(NodeKind::OBJECT) ? 0 : -1; i < (int)l_node.m_inputs.size(); i++)
			{
				const Pin l_pin = { l_node.m_ID, i };
				const float l_distance = std::sqrt(ImLengthSqr(getPinPosition(l_pin) - l_mouse));
				if (l_distance < l_closest)
				{
					l_closest = l_distance;
					m_hoveredPin = l_pin;
				}
			}
			if (m_hoveredPin.exists() || l_isInside)
			{
				m_hoveredNode = l_node.m_ID;
				return;
			}
		}
	}

	float l_closest = 9.0f;
	for (const Node* l_node : l_nodes)
	{
		for (int i = 0; i < (int)l_node->m_inputs.size(); i++)
		{
			if (!l_node->m_inputs[i])
			{
				continue;
			}
			const NodePainter::Curve l_curve(getPinPosition({ l_node->m_inputs[i]->m_ID }), getPinPosition({ l_node->m_ID, i }), m_view.m_zoom);
			if (l_curve.overlaps(l_mouse - ImVec2(9.0f, 9.0f), l_mouse + ImVec2(9.0f, 9.0f)) && l_curve.getDistance(l_mouse) < l_closest)
			{
				l_closest = l_curve.getDistance(l_mouse);
				m_hoveredWire = { l_node->m_ID, i };
			}
		}
	}
}

void NodeEditor::handleMouse()
{
	const ImGuiIO& l_io = ImGui::GetIO();
	if (ImGui::IsItemActivated())
	{
		m_button = GImGui->ActiveIdMouseButton;
		startAction();
	}
	else if (ImGui::IsItemActive())
	{
		m_hasDragged |= ImGui::IsMouseDragPastThreshold(m_button, DRAG_THRESHOLD);
		continueAction();
	}
	else if (ImGui::IsItemDeactivated())
	{
		finishAction();
	}
	else if (m_action == Action::WIRING)
	{
		findWireTarget();
	}
	if (ImGui::IsItemHovered() && l_io.MouseWheel != 0.0f)
	{
		zoomAt(l_io.MousePos, std::pow(1.13f, l_io.MouseWheel));
	}
	if (m_action == Action::PANNING && m_hasDragged)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
	}
	else if (m_hoveredPin.exists())
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	}
}

void NodeEditor::startAction()
{
	const ImGuiIO& l_io = ImGui::GetIO();
	m_hasDragged = false;
	m_pressPosition = toCanvas(l_io.MousePos);
	m_pressedNode = m_hoveredNode;
	if (m_action == Action::WIRING)
	{
		// The wire was hanging on the mouse, and this click puts it down.
		m_action = Action::NONE;
		if (m_button == ImGuiMouseButton_Left)
		{
			finishWire();
		}
		else
		{
			letGoOfWire();
		}
		return;
	}
	if (m_button != ImGuiMouseButton_Left || ImGui::IsKeyDown(ImGuiKey_Space))
	{
		m_action = Action::PANNING;
	}
	else if (m_hoveredPin.exists())
	{
		startWire(m_hoveredPin);
	}
	else if (m_hoveredNode >= 0)
	{
		m_selectedWire = Pin();
		if (!contains(m_selection, m_hoveredNode))
		{
			if (!l_io.KeyShift)
			{
				m_selection.clear();
			}
			m_selection.push_back(m_hoveredNode);
		}
		else if (l_io.KeyShift)
		{
			m_selection.erase(std::find(m_selection.begin(), m_selection.end(), m_hoveredNode));
			return;
		}
		m_startPositions.clear();
		for (int l_ID : getSelection())
		{
			m_startPositions[l_ID] = Scene::getSingleton()->getNode(l_ID)->m_position;
		}
		m_action = Action::MOVING;
	}
	else if (m_hoveredWire.exists())
	{
		m_selection.clear();
		m_selectedWire = m_hoveredWire;
	}
	else if (l_io.MouseClickedCount[0] == 2)
	{
		showAll();
	}
	else
	{
		m_oldSelection = l_io.KeyShift ? m_selection : std::vector<int>();
		select(m_oldSelection);
		m_action = Action::SELECTING;
	}
}

void NodeEditor::continueAction()
{
	if (m_action == Action::WIRING)
	{
		if (m_hasDragged)
		{
			panAtEdges();
		}
		findWireTarget();
	}
	if (!m_hasDragged)
	{
		return;
	}
	if (m_action == Action::PANNING)
	{
		m_view.m_offset = roundPosition(m_view.m_offset + ImGui::GetIO().MouseDelta);
		m_targetView = m_view;
		m_isFitted = false;
	}
	else if (m_action == Action::MOVING)
	{
		panAtEdges();
		moveSelection();
	}
	else if (m_action == Action::SELECTING)
	{
		panAtEdges();
		const ImVec2 l_mouse = toCanvas(ImGui::GetIO().MousePos);
		const ImRect l_frame(ImMin(m_pressPosition, l_mouse), ImMax(m_pressPosition, l_mouse));
		m_selection = m_oldSelection;
		for (const Node* l_node : Scene::getSingleton()->m_nodes)
		{
			if (l_frame.Overlaps(ImRect(l_node->m_position, l_node->m_position + NodePainter::getSize(*l_node))) && !contains(m_oldSelection, l_node->m_ID))
			{
				m_selection.push_back(l_node->m_ID);
			}
		}
	}
}

void NodeEditor::finishAction()
{
	const Action l_action = m_action;
	m_action = Action::NONE;
	switch (l_action)
	{
	case Action::PANNING:
		if (m_button == ImGuiMouseButton_Right && !m_hasDragged)
		{
			const ImVec2 l_mouse = ImGui::GetIO().MousePos;
			findHovered();
			if (m_hoveredNode >= 0)
			{
				if (!contains(m_selection, m_hoveredNode))
				{
					select({ m_hoveredNode });
				}
				ImGui::OpenPopup("Node menu");
			}
			else if (m_hoveredWire.exists())
			{
				select({});
				m_selectedWire = m_hoveredWire;
				ImGui::OpenPopup("Wire menu");
			}
			else
			{
				openAddMenu(l_mouse, toCanvas(l_mouse));
			}
		}
		break;
	case Action::MOVING:
		m_guides.clear();
		if (m_insertion.exists())
		{
			NodeActions::insert(m_pressedNode, m_insertion.m_node, m_insertion.m_input);
			m_insertion = Pin();
		}
		else if (!m_hasDragged && !ImGui::GetIO().KeyShift)
		{
			select({ m_pressedNode });
		}
		break;
	case Action::WIRING:
		if (m_hasDragged)
		{
			finishWire();
		}
		else if (m_wireOrigin.exists())
		{
			// A click on a pin with a wire only selects the wire.
			const Pin l_wire = m_wireOrigin;
			letGoOfWire();
			select({});
			m_selectedWire = l_wire;
		}
		else
		{
			m_isWireLoose = true;
			m_action = Action::WIRING;
		}
		break;
	default:
		break;
	}
}

void NodeEditor::moveSelection()
{
	Scene* l_scene = Scene::getSingleton();
	const ImVec2 l_move = snap(toCanvas(ImGui::GetIO().MousePos) - m_pressPosition);
	for (const auto& l_start : m_startPositions)
	{
		if (Node* l_node = l_scene->getNode(l_start.first))
		{
			l_node->m_position = roundPosition(l_start.second + l_move);
			m_appearances[l_node->m_ID].m_position = l_node->m_position;
		}
	}

	m_insertion = Pin();
	const Node* l_moving = l_scene->getNode(m_pressedNode);
	if (m_startPositions.size() != 1 || !l_moving || !NodeActions::canInsert(m_pressedNode))
	{
		return;
	}
	const ImVec2 l_middle = toScreen(l_moving->m_position + NodePainter::getSize(*l_moving) * 0.5f);
	float l_closest = std::max(30.0f * m_view.m_zoom, 12.0f);
	for (const Node* l_node : l_scene->m_nodes)
	{
		for (int i = 0; i < (int)l_node->m_inputs.size(); i++)
		{
			const Node* l_from = l_node->m_inputs[i];
			if (!l_from || l_from == l_moving || l_node == l_moving)
			{
				continue;
			}
			const NodePainter::Curve l_curve(getPinPosition({ l_from->m_ID }), getPinPosition({ l_node->m_ID, i }), m_view.m_zoom);
			if (l_curve.getDistance(l_middle) < l_closest)
			{
				l_closest = l_curve.getDistance(l_middle);
				m_insertion = { l_node->m_ID, i };
			}
		}
	}
}

// Lines the node under the mouse up with others that are close, so that columns and wires become straight.
ImVec2 NodeEditor::snap(const ImVec2& p_move)
{
	m_guides.clear();
	const Scene* l_scene = Scene::getSingleton();
	const Node* l_moving = l_scene->getNode(m_pressedNode);
	if (ImGui::GetIO().KeyAlt || !l_moving || !m_startPositions.count(m_pressedNode))
	{
		return p_move;
	}
	const ImVec2 l_position = m_startPositions[m_pressedNode] + p_move;
	const float l_middle = NodePainter::getSize(*l_moving).y * 0.5f;
	ImVec2 l_best(7.0f / m_view.m_zoom, 7.0f / m_view.m_zoom);
	const Node* l_column = nullptr;
	const Node* l_row = nullptr;
	const auto l_try = [](float p_distance, float& p_best, const Node* p_node, const Node*& p_found) {
		if (std::fabs(p_distance) < std::fabs(p_best))
		{
			p_best = p_distance;
			p_found = p_node;
		}
	};
	for (const Node* l_node : l_scene->m_nodes)
	{
		if (m_startPositions.count(l_node->m_ID) || !isInView(l_node->m_position, l_node->m_position + NodePainter::getSize(*l_node)))
		{
			continue;
		}
		l_try(l_node->m_position.x - l_position.x, l_best.x, l_node, l_column);
		l_try(l_node->m_position.y + NodePainter::getSize(*l_node).y * 0.5f - l_position.y - l_middle, l_best.y, l_node, l_row);
		// A wire between the two can also be straight.
		for (int i = 0; i < (int)l_node->m_inputs.size(); i++)
		{
			if (l_node->m_inputs[i] == l_moving)
			{
				l_try(l_node->m_position.y + NodePainter::getInputPin(*l_node, i).y - l_position.y - l_middle, l_best.y, l_node, l_row);
			}
		}
		for (int i = 0; i < (int)l_moving->m_inputs.size(); i++)
		{
			if (l_moving->m_inputs[i] == l_node)
			{
				l_try(l_node->m_position.y + NodePainter::getOutputPin(*l_node).y - l_position.y - NodePainter::getInputPin(*l_moving, i).y, l_best.y, l_node, l_row);
			}
		}
	}

	ImVec2 l_move = p_move;
	if (l_column)
	{
		l_move.x += l_best.x;
		const float l_x = l_column->m_position.x + NODE_WIDTH * 0.5f, l_top = l_position.y + l_middle, l_bottom = l_column->m_position.y + NodePainter::getSize(*l_column).y * 0.5f;
		m_guides.push_back(ImVec2(l_x, l_top));
		m_guides.push_back(ImVec2(l_x, l_bottom));
	}
	if (l_row)
	{
		l_move.y += l_best.y;
		const float l_y = l_position.y + l_best.y + l_middle;
		m_guides.push_back(ImVec2(l_position.x + NODE_WIDTH * 0.5f, l_y));
		m_guides.push_back(ImVec2(l_row->m_position.x + NODE_WIDTH * 0.5f, l_y));
	}
	return l_move;
}

// PULLING WIRES

void NodeEditor::startWire(const Pin& p_pin)
{
	const Scene* l_scene = Scene::getSingleton();
	const Node* l_node = l_scene->getNode(p_pin.m_node);
	letGoOfWire();
	m_action = Action::WIRING;
	m_wireStart = p_pin;
	if (p_pin.isInput() && l_node->m_inputs[p_pin.m_input])
	{
		// Takes the wire that is there by its end.
		m_wireOrigin = p_pin;
		m_wireStart = { l_node->m_inputs[p_pin.m_input]->m_ID };
	}
	m_wireEnd = getPinPosition(p_pin);
	const Node* l_start = l_scene->getNode(m_wireStart.m_node);
	for (const Node* l_other : l_scene->m_nodes)
	{
		if (m_wireStart.isInput() ? l_scene->canConnect(l_other, l_start, m_wireStart.m_input) : l_scene->canConnect(l_start, l_other, 0))
		{
			m_fittingNodes.insert(l_other->m_ID);
		}
	}
}

void NodeEditor::findWireTarget()
{
	const Scene* l_scene = Scene::getSingleton();
	const ImVec2 l_mouse = ImGui::GetIO().MousePos;
	m_wireTarget = Pin();
	float l_closest = ATTRACTION;
	for (int l_ID : m_fittingNodes)
	{
		const Node* l_node = l_scene->getNode(l_ID);
		if (!l_node)
		{
			continue;
		}
		const ImRect l_rect(toScreen(l_node->m_position), toScreen(l_node->m_position + NodePainter::getSize(*l_node)));
		const bool l_isInside = l_rect.Contains(l_mouse);
		if (l_isInside)
		{
			// Anywhere on a node is fine. A free input comes first, and otherwise the closest one gives up its wire.
			l_closest = FLT_MAX;
			m_wireTarget = Pin();
			const int l_free = NodeActions::findFreeInput(*l_node);
			if (!m_wireStart.isInput() && l_free >= 0)
			{
				m_wireTarget = { l_ID, l_free };
				break;
			}
		}
		for (int i = m_wireStart.isInput() ? -1 : 0; i < (m_wireStart.isInput() ? 0 : (int)l_node->m_inputs.size()); i++)
		{
			const float l_distance = std::sqrt(ImLengthSqr(getPinPosition({ l_ID, i }) - l_mouse));
			if (l_distance < l_closest)
			{
				l_closest = l_distance;
				m_wireTarget = { l_ID, i };
			}
		}
		if (l_isInside)
		{
			break;
		}
	}

	const float l_pull = theme::animate(ImGui::GetID("pull"), m_wireTarget.exists() ? 1.0f : 0.0f, 0.0f, 30.0f);
	m_wireEnd = m_wireTarget.exists() ? ImLerp(l_mouse, getPinPosition(m_wireTarget), l_pull) : l_mouse;
}

void NodeEditor::finishWire()
{
	Scene* l_scene = Scene::getSingleton();
	const ImVec2 l_mouse = ImGui::GetIO().MousePos;
	findWireTarget();
	if (m_wireTarget.exists())
	{
		const Pin l_input = m_wireStart.isInput() ? m_wireStart : m_wireTarget;
		const int l_from = m_wireStart.isInput() ? m_wireTarget.m_node : m_wireStart.m_node;
		if (!m_wireOrigin.exists())
		{
			NodeActions::connect(l_from, l_input.m_node, l_input.m_input);
		}
		else if (!(m_wireOrigin == l_input))
		{
			NodeActions::moveWire(m_wireOrigin.m_node, m_wireOrigin.m_input, l_input.m_node, l_input.m_input);
		}
		letGoOfWire();
	}
	else if (m_wireOrigin.exists())
	{
		l_scene->disconnect(l_scene->getNode(m_wireOrigin.m_node), m_wireOrigin.m_input);
		letGoOfWire();
	}
	else if (ImRect(m_corner, m_corner + m_size).Contains(l_mouse))
	{
		m_isWireWaiting = true;
		m_isWireLoose = false;
		m_addPosition = toCanvas(l_mouse);
		AddMenu::open(l_mouse + ImVec2(12.0f, -20.0f), !m_wireStart.isInput(), m_wireStart.isInput());
	}
	else
	{
		letGoOfWire();
	}
}

void NodeEditor::letGoOfWire()
{
	m_wireStart = Pin();
	m_wireOrigin = Pin();
	m_wireTarget = Pin();
	m_fittingNodes.clear();
	m_isWireLoose = false;
	m_isWireWaiting = false;
}

// DRAWING

void NodeEditor::addAppearances()
{
	const double l_now = ImGui::GetTime();
	const ImRect l_bounds = getBounds(getAllIDs());
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		const auto l_entry = m_appearances.try_emplace(l_node->m_ID);
		if (l_entry.second)
		{
			Appearance& l_appearance = l_entry.first->second;
			l_appearance.m_type = l_node->m_type;
			l_appearance.m_position = l_node->m_position;
			l_appearance.m_size = NodePainter::getSize(*l_node);
			// The nodes of a scene appear from left to right.
			l_appearance.m_start = m_isNewScene ? l_now + 0.3 * (l_node->m_position.x - l_bounds.Min.x) / l_bounds.GetWidth() : l_now;
		}
	}
}

void NodeEditor::updateAppearances()
{
	const Scene* l_scene = Scene::getSingleton();
	const double l_now = ImGui::GetTime();
	const int l_frame = ImGui::GetFrameCount();
	m_selection = getSelection();
	const Node* l_wireEnd = l_scene->getNode(m_selectedWire.m_node);
	if (!l_wireEnd || m_selectedWire.m_input >= (int)l_wireEnd->m_inputs.size() || !l_wireEnd->m_inputs[m_selectedWire.m_input])
	{
		m_selectedWire = Pin();
	}
	m_shown = NodeActions::findShown();

	addAppearances();
	const bool l_isWiring = m_action == Action::WIRING || m_isWireWaiting;
	for (const Node* l_node : l_scene->m_nodes)
	{
		Appearance& l_appearance = m_appearances[l_node->m_ID];
		if (l_appearance.m_type != l_node->m_type)
		{
			l_appearance.m_type = l_node->m_type;
		}
		l_appearance.m_size = NodePainter::getSize(*l_node);
		l_appearance.m_lastFrame = l_frame;
		l_appearance.m_isSelected = false;
		theme::approach(l_appearance.m_position.x, l_node->m_position.x, 18.0f, 0.3f);
		theme::approach(l_appearance.m_position.y, l_node->m_position.y, 18.0f, 0.3f);
		if (l_now >= l_appearance.m_start)
		{
			theme::spring(l_appearance.m_scale, l_appearance.m_growth, 1.0f);
		}
		else
		{
			theme::requestFrame();
		}
		const bool l_isFitting = !l_isWiring || l_node->m_ID == m_wireStart.m_node || m_fittingNodes.count(l_node->m_ID);
		theme::approach(l_appearance.m_presence, !l_isFitting ? 0.3f : m_shown.count(l_node->m_ID) || l_isWiring ? 1.0f : 0.6f);
		theme::approach(l_appearance.m_hover, l_node->m_ID == m_hoveredNode || l_node->m_ID == m_wireTarget.m_node ? 1.0f : 0.0f);
	}
	for (int l_ID : m_selection)
	{
		m_appearances[l_ID].m_isSelected = true;
	}
	for (auto& l_entry : m_appearances)
	{
		theme::approach(l_entry.second.m_selection, l_entry.second.m_isSelected ? 1.0f : 0.0f, 24.0f);
	}
}

void NodeEditor::drawWires(ImDrawList* p_drawList)
{
	const Scene* l_scene = Scene::getSingleton();
	const double l_now = ImGui::GetTime();
	for (const Node* l_node : l_scene->m_nodes)
	{
		for (int i = 0; i < (int)l_node->m_inputs.size(); i++)
		{
			const Node* l_from = l_node->m_inputs[i];
			const uint64_t l_key = getWireKey(l_node->m_ID, i);
			if (!l_from)
			{
				m_wires.erase(l_key);
				continue;
			}
			WireAppearance& l_wire = m_wires[l_key];
			if (l_wire.m_from != l_from->m_ID)
			{
				l_wire.m_from = l_from->m_ID;
				l_wire.m_start = m_isNewScene ? -10.0 : l_now;
			}
			const Pin l_pin = { l_node->m_ID, i };
			const Appearance& l_first = m_appearances[l_from->m_ID];
			const Appearance& l_second = m_appearances[l_node->m_ID];
			if ((m_wireOrigin == l_pin && m_action == Action::WIRING && m_hasDragged) || l_first.m_scale < 0.1f || l_second.m_scale < 0.1f)
			{
				continue;
			}

			// New wires still swing a little.
			const float l_age = (float)(l_now - l_wire.m_start), l_energy = l_age < 1.0f ? std::exp(-5.0f * l_age) : 0.0f;
			if (l_energy > 0.0f)
			{
				theme::requestFrame();
			}
			const NodePainter::Curve l_curve(getPinPosition({ l_from->m_ID }), getPinPosition(l_pin), m_view.m_zoom, 26.0f * m_view.m_zoom * l_energy * std::sin(30.0f * l_age));
			if (!l_curve.overlaps(m_corner, m_corner + m_size))
			{
				continue;
			}
			const float l_presence = std::min(l_first.m_presence, l_second.m_presence);
			const float l_glow = l_pin == m_insertion ? 1.0f : std::max(l_energy, l_pin == m_hoveredWire || l_pin == m_selectedWire ? 0.7f : 0.0f);
			if (l_pin == m_selectedWire)
			{
				p_drawList->AddBezierCubic(l_curve.m_points[0], l_curve.m_points[1], l_curve.m_points[2], l_curve.m_points[3], ImGui::GetColorU32(theme::PINK), 9.0f * m_view.m_zoom + 2.0f);
			}
			NodePainter::drawWire(p_drawList, l_curve, theme::mix(theme::CANVAS, theme::getColor(*l_from->m_type), l_presence), m_view.m_zoom, l_glow);
		}
	}
}

void NodeEditor::drawPulledWire(ImDrawList* p_drawList)
{
	const Node* l_start = Scene::getSingleton()->getNode(m_wireStart.m_node);
	if (!l_start || (m_action == Action::WIRING && !m_hasDragged && !m_isWireLoose))
	{
		return;
	}
	const ImVec2 l_pin = getPinPosition(m_wireStart), l_end = m_isWireWaiting ? toScreen(m_addPosition) : m_wireEnd;
	const Node* l_from = m_wireStart.isInput() ? Scene::getSingleton()->getNode(m_wireTarget.m_node) : l_start;
	const ImU32 l_color = l_from ? theme::getColor(*l_from->m_type) : theme::QUIET;
	const NodePainter::Curve l_curve = m_wireStart.isInput() ? NodePainter::Curve(l_end, l_pin, m_view.m_zoom) : NodePainter::Curve(l_pin, l_end, m_view.m_zoom);
	NodePainter::drawWire(p_drawList, l_curve, l_color, m_view.m_zoom, m_wireTarget.exists() ? 1.0f : 0.4f);
	NodePainter::drawPin(p_drawList, l_end, m_view.m_zoom, l_color, l_color, 0.4f, 1.0f);
}

void NodeEditor::drawNodes(ImDrawList* p_drawList)
{
	for (bool l_isSelected : { false, true })
	{
		for (const Node* l_node : Scene::getSingleton()->m_nodes)
		{
			const Appearance& l_appearance = m_appearances[l_node->m_ID];
			const ImVec2 l_margin(16.0f, 16.0f);
			if (l_appearance.m_isSelected == l_isSelected && l_appearance.m_scale > 0.02f
				&& isInView(l_appearance.m_position - l_margin, l_appearance.m_position + l_appearance.m_size + l_margin))
			{
				drawNode(p_drawList, *l_node);
			}
		}
	}
}

void NodeEditor::drawNode(ImDrawList* p_drawList, const Node& p_node)
{
	const Appearance& l_appearance = m_appearances[p_node.m_ID];
	const float l_zoom = m_view.m_zoom * l_appearance.m_scale;
	const ImVec2 l_middle = toScreen(l_appearance.m_position + l_appearance.m_size * 0.5f), l_size = l_appearance.m_size * l_zoom;
	NodePainter::Look l_look;
	l_look.m_hover = l_appearance.m_hover;
	l_look.m_selection = l_appearance.m_selection;
	l_look.m_presence = l_appearance.m_presence;
	l_look.m_isIncomplete = ShaderGenerator::getSingleton()->isIncomplete(p_node.m_ID);
	const ImVec2 l_corner = l_middle - l_size * 0.5f;
	NodePainter::drawNode(p_drawList, p_node, l_corner, l_zoom, l_look);
	const std::string l_ID = std::to_string(p_node.m_ID);
	ItemFinder::add(p_node.m_type->m_label + "##node " + l_ID, l_corner, l_corner + l_size);

	const ImU32 l_color = theme::getColor(*p_node.m_type);
	const bool l_isWiring = m_action == Action::WIRING || m_isWireWaiting;
	for (int i = p_node.is(NodeKind::OBJECT) ? 0 : -1; i < (int)p_node.m_inputs.size(); i++)
	{
		const Pin l_pin = { p_node.m_ID, i };
		const bool l_isFitting = l_isWiring && l_pin.isInput() != m_wireStart.isInput() && m_fittingNodes.count(p_node.m_ID);
		const bool l_isHovered = l_isWiring ? l_pin == m_wireTarget : l_pin == m_hoveredPin;
		// Only the pins that do something are worth an animation.
		const float l_glow = l_isHovered || l_isFitting ? theme::animate(ImHashData(&l_pin, sizeof(l_pin)), l_isHovered ? 1.0f : 0.45f, 0.0f, 24.0f) : 0.0f;
		const Node* l_from = l_pin.isInput() ? p_node.m_inputs[i] : &p_node;
		const ImVec2 l_position = getPinPosition(l_pin);
		NodePainter::drawPin(p_drawList, l_position, l_zoom, l_color, l_from ? theme::getColor(*l_from->m_type) : 0, l_glow, l_appearance.m_presence);

		const ImVec2 l_reach(NodePainter::PIN_REACH * 0.5f * l_zoom, NodePainter::PIN_REACH * 0.5f * l_zoom);
		ItemFinder::add(l_pin.isInput() ? "##input " + l_ID + " " + std::to_string(i) : "##output " + l_ID, l_position - l_reach, l_position + l_reach);

		// The names of the inputs only matter to someone who is about to connect something.
		const bool l_isTarget = l_isWiring ? l_pin == m_wireTarget : p_node.m_ID == m_hoveredNode;
		if (l_pin.isInput() && p_node.m_inputs.size() > 1 && l_isTarget && l_zoom > 0.5f)
		{
			const std::string& l_name = p_node.m_type->m_inputs[i];
			const ImVec2 l_textSize = theme::getTextSize(l_name, 16.0f);
			const ImVec2 l_text(l_position.x - 18.0f * l_zoom - l_textSize.x, l_position.y - 8.0f);
			p_drawList->AddRectFilled(l_text - ImVec2(8.0f, 2.0f), l_text + l_textSize + ImVec2(8.0f, 3.0f), ImGui::GetColorU32(theme::rgb(0x0D0A1A)), 10.0f);
			theme::drawText(p_drawList, l_text, theme::TEXT, l_name, 16.0f);
		}
	}
}

// Nodes that were deleted shrink until nothing is left of them.
void NodeEditor::drawVanishing(ImDrawList* p_drawList)
{
	const int l_frame = ImGui::GetFrameCount();
	for (auto l_entry = m_appearances.begin(); l_entry != m_appearances.end();)
	{
		Appearance& l_appearance = l_entry->second;
		if (l_appearance.m_lastFrame == l_frame)
		{
			++l_entry;
			continue;
		}
		theme::approach(l_appearance.m_scale, 0.0f, 22.0f, 0.05f);
		if (l_appearance.m_scale == 0.0f)
		{
			l_entry = m_appearances.erase(l_entry);
			continue;
		}
		const ImVec2 l_middle = toScreen(l_appearance.m_position + l_appearance.m_size * 0.5f), l_half = l_appearance.m_size * (0.5f * m_view.m_zoom * l_appearance.m_scale);
		const ImU32 l_color = theme::fade(theme::getColor(*l_appearance.m_type), l_appearance.m_scale * 0.6f);
		p_drawList->AddRectFilled(l_middle - l_half, l_middle + l_half, ImGui::GetColorU32(l_color), theme::NODE_ROUNDING * m_view.m_zoom * l_appearance.m_scale);
		++l_entry;
	}
}

void NodeEditor::draw()
{
	const ImVec2 l_size = ImGui::GetContentRegionAvail();
	if (l_size.x < 1.0f || l_size.y < 1.0f)
	{
		return;
	}
	m_corner = ImGui::GetCursorScreenPos();
	if (m_isNewScene)
	{
		m_size = l_size;
		startView();
	}
	else if (l_size.x != m_size.x || l_size.y != m_size.y)
	{
		keepViewOnResize(l_size);
	}

	ImGui::InvisibleButton("Canvas", l_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_AllowItemOverlap);
	ImGui::SetItemAllowOverlap();
	addAppearances();
	if (m_wireStart.exists() && !Scene::getSingleton()->getNode(m_wireStart.m_node))
	{
		m_action = Action::NONE;
		letGoOfWire();
	}
	findHovered();
	handleMouse();
	moveView();
	updateAppearances();

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImVec2 l_end = m_corner + m_size;
	l_drawList->PushClipRect(m_corner, l_end, true);
	l_drawList->AddRectFilled(m_corner, l_end, ImGui::GetColorU32(theme::CANVAS));
	NodePainter::drawGrid(l_drawList, m_corner, l_end, m_corner + m_view.m_offset, m_view.m_zoom);
	drawWires(l_drawList);
	drawVanishing(l_drawList);
	drawNodes(l_drawList);
	drawPulledWire(l_drawList);
	m_isNewScene = false;

	for (size_t i = 0; i + 1 < m_guides.size(); i += 2)
	{
		l_drawList->AddLine(toScreen(m_guides[i]), toScreen(m_guides[i + 1]), ImGui::GetColorU32(theme::fade(theme::TEAL, 0.5f)), 1.5f);
	}
	if (m_action == Action::SELECTING && m_hasDragged)
	{
		const ImVec2 l_start = toScreen(m_pressPosition), l_mouse = ImGui::GetIO().MousePos;
		l_drawList->AddRectFilled(ImMin(l_start, l_mouse), ImMax(l_start, l_mouse), ImGui::GetColorU32(theme::fade(theme::PINK, 0.12f)), 6.0f);
		l_drawList->AddRect(ImMin(l_start, l_mouse), ImMax(l_start, l_mouse), ImGui::GetColorU32(theme::fade(theme::PINK, 0.8f)), 6.0f, 0, 1.5f);
	}
	theme::maskCorners(l_drawList, m_corner, l_end, theme::CARD_ROUNDING, theme::BACKGROUND);
	l_drawList->PopClipRect();

	if (Scene::getSingleton()->m_nodes.empty())
	{
		drawEmptyState();
	}
	drawControls();
	drawMenus();
}

void NodeEditor::openAddMenu(const ImVec2& p_screenCorner, const ImVec2& p_position)
{
	m_addPosition = p_position;
	AddMenu::open(p_screenCorner);
}

void NodeEditor::openAddMenu()
{
	CodeEditor::close();
	const ImVec2 l_mouse = ImGui::GetIO().MousePos;
	if (ImRect(m_corner, m_corner + m_size).Contains(l_mouse))
	{
		openAddMenu(l_mouse, toCanvas(l_mouse));
	}
	else
	{
		openAddMenu(m_corner + ImVec2(14.0f, 60.0f), findPositionForNew());
	}
}

// Something to click on right away when there is nothing yet.
void NodeEditor::drawEmptyState()
{
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImVec2 l_middle = m_corner + m_size * 0.5f;
	theme::drawTextCentered(l_drawList, l_middle - ImVec2(0.0f, 92.0f), theme::TEXT, "What do you want to start with?", 24.0f, true);
	const char* const l_names[] = { "Sphere", "Box", "Torus", "Capsule" };
	const float l_step = std::min(m_size.x / IM_ARRAYSIZE(l_names), 100.0f);
	for (int i = 0; i < IM_ARRAYSIZE(l_names); i++)
	{
		const NodeTypePointer l_type = findNodeType(l_names[i]);
		const ImVec2 l_place = l_middle + ImVec2((i - (IM_ARRAYSIZE(l_names) - 1) * 0.5f) * l_step, -20.0f);
		ImGui::SetCursorScreenPos(l_place - ImVec2(l_step * 0.5f, 40.0f));
		const bool l_isPressed = ImGui::InvisibleButton(("start " + l_type->m_label).c_str(), ImVec2(l_step, 104.0f));
		const float l_scale = theme::spring(ImGui::GetItemID(), ImGui::IsItemActive() ? 0.9f : ImGui::IsItemHovered() ? 1.12f : 1.0f, 0.3f);
		l_drawList->AddCircleFilled(l_place, 32.0f * l_scale, ImGui::GetColorU32(theme::getColor(*l_type)));
		theme::drawTextCentered(l_drawList, l_place, theme::INK, theme::getIcon(*l_type), 38.0f * l_scale);
		theme::drawTextCentered(l_drawList, l_place + ImVec2(0.0f, 50.0f), theme::QUIET, l_type->m_label);
		if (l_isPressed)
		{
			addNode(l_type);
		}
	}
}

std::string NodeEditor::getHint() const
{
	if (m_action == Action::WIRING || m_isWireWaiting)
	{
		return m_isWireWaiting || m_wireTarget.exists() ? "" : m_isWireLoose ? "Click where the wire should go" : "Drop it on a node, or on nothing to add one";
	}
	if (m_action == Action::MOVING && m_hasDragged)
	{
		return m_insertion.exists() ? "Let go to put it in between" : "";
	}
	if (m_selectedWire.exists())
	{
		return "Press Delete to take the wire off";
	}
	if (m_hoveredPin.exists())
	{
		return m_hoveredPin.isInput() ? "Drag from here to choose what goes in" : "Drag from here to use this somewhere else";
	}
	return m_selection.empty() && !Scene::getSingleton()->m_nodes.empty() ? "Click a node to change it, right click to add more" : "";
}

void NodeEditor::drawControls()
{
	ImGui::SetCursorScreenPos(m_corner + ImVec2(14.0f, 14.0f));
	if (theme::button(ICON_PLUS "  Add"))
	{
		openAddMenu(m_corner + ImVec2(14.0f, 58.0f), findPositionForNew());
	}
	theme::tooltip("Everything you can add. A right click opens this too.");
	const std::string l_hint = getHint();
	const ImVec2 l_hintSize = theme::getTextSize(l_hint, 16.0f), l_hintCorner(ImGui::GetItemRectMax().x + 16.0f, m_corner.y + 14.0f + (theme::ROW_SIZE - 16.0f) * 0.5f);
	if (!l_hint.empty() && l_hintCorner.x + l_hintSize.x + 16.0f < m_corner.x + m_size.x)
	{
		const float l_opacity = theme::animate(ImGui::GetID(l_hint.c_str()), 1.0f, 0.0f, 10.0f);
		// There can be nodes behind it.
		ImGui::GetWindowDrawList()->AddRectFilled(l_hintCorner - ImVec2(8.0f, 4.0f), l_hintCorner + l_hintSize + ImVec2(8.0f, 5.0f), ImGui::GetColorU32(theme::fade(theme::CANVAS, 0.85f * l_opacity)), 10.0f);
		theme::drawText(ImGui::GetWindowDrawList(), l_hintCorner, theme::fade(theme::QUIET, l_opacity), l_hint, 16.0f);
	}

	const float l_size = 30.0f;
	const ImVec2 l_corner(m_corner.x + 14.0f, m_corner.y + m_size.y - l_size - 18.0f);
	const float l_percentWidth = 48.0f, l_width = 3.0f * l_size + l_percentWidth + 8.0f;
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_corner - ImVec2(4.0f, 4.0f), l_corner + ImVec2(l_width - 4.0f, l_size + 4.0f), ImGui::GetColorU32(theme::fade(theme::PANEL, 0.92f)), theme::FIELD_ROUNDING + 4.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
	ImGui::SetCursorScreenPos(l_corner);
	const ImVec2 l_middle = m_corner + m_size * 0.5f;
	if (theme::iconButton(ICON_MINUS, "Zoom out", false, "", l_size))
	{
		zoomAt(l_middle, 1.0f / 1.3f);
	}
	ImGui::SameLine();
	char l_percent[16];
	snprintf(l_percent, sizeof(l_percent), "%d%%", (int)std::lround(m_targetView.m_zoom * 100.0f));
	const ImVec2 l_place = ImGui::GetCursorScreenPos();
	if (ImGui::InvisibleButton("Zoom to 100%", ImVec2(l_percentWidth, l_size)))
	{
		zoomAt(l_middle, 1.0f / m_targetView.m_zoom);
	}
	theme::drawTextCentered(l_drawList, l_place + ImVec2(l_percentWidth, l_size) * 0.5f, ImGui::IsItemHovered() ? theme::TEXT : theme::QUIET, l_percent, 16.0f);
	theme::tooltip("Zoom to 100%");
	ImGui::SameLine();
	if (theme::iconButton(ICON_PLUS, "Zoom in", false, "", l_size))
	{
		zoomAt(l_middle, 1.3f);
	}
	ImGui::SameLine();
	if (theme::iconButton(ICON_FRAME_CORNERS, "Show everything", false, "F", l_size))
	{
		showAll();
	}
	ImGui::PopStyleVar();
}

void NodeEditor::drawMenus()
{
	if (const NodeTypePointer l_type = AddMenu::draw())
	{
		handleChoice(l_type);
	}
	else if (!AddMenu::isOpen() && (m_isWireWaiting || m_action != Action::MOVING))
	{
		if (m_isWireWaiting)
		{
			letGoOfWire();
		}
		m_insertion = Pin();
	}

	if (theme::beginMenu("Node menu", 230.0f))
	{
		const std::vector<int> l_selection = getSelection();
		if (l_selection.size() == 1)
		{
			if (theme::menuItem(ICON_PLUS, "Add something behind it", "Tab"))
			{
				openAddMenu(ImGui::GetIO().MousePos, m_pressPosition);
			}
			if (!m_shown.count(l_selection[0]) && theme::menuItem(ICON_EYE, "Show it in the picture"))
			{
				reveal({ l_selection[0], NodeActions::show(l_selection[0]) });
			}
		}
		if (theme::menuItem(ICON_STACK, "Duplicate", GUI::getShortcut("D")))
		{
			duplicateSelection();
		}
		if (theme::menuItem(ICON_COPY, "Copy", GUI::getShortcut("C")))
		{
			copySelection();
		}
		if (theme::menuItem(ICON_SCISSORS, "Cut", GUI::getShortcut("X")))
		{
			cutSelection();
		}
		if (theme::menuItem(ICON_TRASH, "Delete", "Del", theme::RED))
		{
			deleteSelection();
		}
		theme::endMenu();
	}
	if (theme::beginMenu("Wire menu", 230.0f))
	{
		if (theme::menuItem(ICON_PLUS, "Add something in between"))
		{
			m_insertion = m_selectedWire;
			m_addPosition = m_pressPosition;
			AddMenu::open(ImGui::GetIO().MousePos, true, true);
		}
		if (theme::menuItem(ICON_TRASH, "Take the wire off", "Del", theme::RED))
		{
			deleteSelection();
		}
		theme::endMenu();
	}
}

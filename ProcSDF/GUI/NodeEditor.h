#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "ImGUI/imgui.h"
#include "Scene/NodeType.h"
struct Node;

// The canvas with the nodes and the wires between them.
// It knows nodes by their IDs, because undo makes all of them again.
class NodeEditor
{
private:
	static NodeEditor* s_nodeEditor;

	// Which part of the canvas can be seen: where the position 0, 0 is, relative to the corner, and how big things are.
	struct View
	{
		ImVec2 m_offset = ImVec2(0.0f, 0.0f);
		float m_zoom = 1.0f;
	};
	// How a node looks right now, on the way to how it should look.
	struct Appearance
	{
		NodeTypePointer m_type;
		ImVec2 m_position;
		ImVec2 m_size;
		// New nodes pop up at this moment.
		double m_start = 0.0;
		float m_scale = 0.0f;
		float m_growth = 0.0f;
		float m_hover = 0.0f;
		float m_selection = 0.0f;
		float m_presence = 1.0f;
		bool m_isSelected = false;
		int m_lastFrame = 0;
	};
	struct WireAppearance
	{
		int m_from = -1;
		double m_start = 0.0;
	};
	// An output, or an input with a number.
	struct Pin
	{
		int m_node = -1;
		int m_input = -1;

		bool exists() const
		{
			return m_node >= 0;
		}
		bool isInput() const
		{
			return m_input >= 0;
		}
		bool operator==(const Pin& p_other) const
		{
			return m_node == p_other.m_node && m_input == p_other.m_input;
		}
	};
	enum class Action
	{
		NONE,
		PANNING,
		SELECTING, // with a frame
		MOVING,
		WIRING
	};

	ImVec2 m_corner = ImVec2(0.0f, 0.0f);
	ImVec2 m_size = ImVec2(0.0f, 0.0f);
	View m_view;
	// The view goes here smoothly.
	View m_targetView;
	// Whether all nodes should stay in view when the canvas gets another size.
	bool m_isFitted = true;
	bool m_isNewScene = true;

	std::unordered_map<int, Appearance> m_appearances;
	std::unordered_map<uint64_t, WireAppearance> m_wires;
	std::unordered_set<int> m_shown;

	// In the order in which they were selected.
	std::vector<int> m_selection;
	// The input that the selected wire goes to.
	Pin m_selectedWire;
	int m_hoveredNode = -1;
	Pin m_hoveredPin;
	Pin m_hoveredWire;

	Action m_action = Action::NONE;
	int m_button = 0;
	// Where and on what the mouse was pressed, as a position of the canvas.
	ImVec2 m_pressPosition;
	int m_pressedNode = -1;
	bool m_hasDragged = false;
	std::vector<int> m_oldSelection;
	std::unordered_map<int, ImVec2> m_startPositions;
	// Lines that show what a moving node lines up with, in positions of the canvas.
	std::vector<ImVec2> m_guides;
	// The wire that a node would go into, either the one that moves or the one that gets chosen in the menu.
	Pin m_insertion;

	// The end of the wire in someone's hand that is already somewhere.
	Pin m_wireStart;
	// The input that the wire was taken off from.
	Pin m_wireOrigin;
	// The nodes that the other end can go to, and the pin where it would go right now.
	std::unordered_set<int> m_fittingNodes;
	Pin m_wireTarget;
	ImVec2 m_wireEnd;
	// Whether the wire follows the mouse without a button, because someone only clicked on the pin.
	bool m_isWireLoose = false;
	// Whether the wire waits for a choice in the menu.
	bool m_isWireWaiting = false;

	ImVec2 m_addPosition;
	std::string m_clipboard;

	ImVec2 toScreen(const ImVec2& p_position) const;
	ImVec2 toCanvas(const ImVec2& p_screenPosition) const;
	ImVec2 getPinPosition(const Pin& p_pin) const;
	bool isInView(const ImVec2& p_min, const ImVec2& p_max) const;
	View getFittingView(const std::vector<int>& p_IDs) const;
	// Where the view is when a scene opens.
	void startView();
	void keepViewOnResize(const ImVec2& p_newSize);
	void moveView();
	void zoomAt(const ImVec2& p_screenPosition, float p_factor);
	void panAtEdges();

	// Every node has to have an appearance before anything asks where it is.
	void addAppearances();
	void updateAppearances();
	void findHovered();
	void handleMouse();
	void startAction();
	void continueAction();
	void finishAction();
	void moveSelection();
	ImVec2 snap(const ImVec2& p_move);

	void startWire(const Pin& p_pin);
	void findWireTarget();
	void finishWire();
	void letGoOfWire();

	void openAddMenu(const ImVec2& p_screenCorner, const ImVec2& p_position);
	void handleChoice(const NodeTypePointer& p_type);
	ImVec2 findPositionForNew() const;

	void drawWires(ImDrawList* p_drawList);
	void drawPulledWire(ImDrawList* p_drawList);
	void drawNodes(ImDrawList* p_drawList);
	void drawNode(ImDrawList* p_drawList, const Node& p_node);
	void drawVanishing(ImDrawList* p_drawList);
	void drawControls();
	// What people can do right now, in a few words.
	std::string getHint() const;
	void drawEmptyState();
	void drawMenus();
public:
	static NodeEditor* getSingleton() {
		if (!s_nodeEditor)
		{
			s_nodeEditor = new NodeEditor();
		}
		return s_nodeEditor;
	}

	// Fills the space that is available.
	void draw();
	// Forgets what is selected and where the view is, for when another scene was opened.
	void reset();

	// The IDs of the selected nodes. All of them exist.
	std::vector<int> getSelection() const;
	void select(const std::vector<int>& p_IDs);
	void selectAll();
	// Selects a node and goes there.
	void show(int p_ID);
	// Moves the view until these can be seen.
	void reveal(const std::vector<int>& p_IDs);
	void showAll();

	// Adds a node where it makes sense, see NodeActions::add.
	void addNode(const NodeTypePointer& p_type);
	// Opens the menu for that at the mouse, or in the middle if the mouse is somewhere else.
	void openAddMenu();
	// These work with what is selected, which can also be a wire when it comes to deleting.
	void deleteSelection();
	void duplicateSelection();
	void copySelection();
	void cutSelection();
	void paste();
	// All nodes when at most one is selected.
	void arrangeSelection();

	// Stops what someone is in the middle of, or deselects everything. Returns false when there was nothing to stop.
	bool cancel();
};

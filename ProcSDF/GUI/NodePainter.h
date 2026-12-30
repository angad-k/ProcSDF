#pragma once
#include <string>
#include "ImGUI/imgui.h"
#include "Scene/Node.h"

// Draws the parts of the node editor. Sizes are in the units of Node::m_position, positions and the zoom belong to the
// screen.
namespace NodePainter
{
	// How close to the middle of a pin counts as being on it.
	const float PIN_REACH = 14.0f;

	// The size of a node, and where its pins are relative to its top left corner.
	ImVec2 getSize(const Node& p_node);
	ImVec2 getInputPin(const Node& p_node, int p_input);
	ImVec2 getOutputPin(const Node& p_node);

	// What is special about a node right now. The numbers go from 0 to 1, so that they can change smoothly.
	struct Look
	{
		float m_hover = 0.0f;
		float m_selection = 0.0f;
		// Less than 1 for nodes that don't matter at the moment.
		float m_presence = 1.0f;
		// Whether it misses something.
		bool m_isIncomplete = false;
	};
	void drawNode(ImDrawList* p_drawList, const Node& p_node, const ImVec2& p_corner, float p_zoom, const Look& p_look);
	// The color is the one of the wire, or 0 when there is none. The glow makes it bigger.
	void drawPin(ImDrawList* p_drawList, const ImVec2& p_middle, float p_zoom, ImU32 p_nodeColor, ImU32 p_wireColor, float p_glow, float p_presence);

	// A wire hangs between two points like this.
	struct Curve
	{
		ImVec2 m_points[4];

		// The swing moves its middle up or down.
		Curve(const ImVec2& p_start, const ImVec2& p_end, float p_zoom, float p_swing = 0.0f);
		float getDistance(const ImVec2& p_position) const;
		bool overlaps(const ImVec2& p_min, const ImVec2& p_max) const;
	};
	void drawWire(ImDrawList* p_drawList, const Curve& p_curve, ImU32 p_color, float p_zoom, float p_glow = 0.0f);

	// The dots behind the nodes. The offset is where the position 0, 0 is on the screen.
	void drawGrid(ImDrawList* p_drawList, const ImVec2& p_min, const ImVec2& p_max, const ImVec2& p_offset, float p_zoom);

	// The values that people would ask for first, like "Radius 1.2".
	std::string summarize(const Node& p_node);
}

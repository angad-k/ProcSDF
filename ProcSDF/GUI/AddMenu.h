#pragma once
#include "ImGUI/imgui.h"
#include "Scene/NodeType.h"

// The menu for adding nodes: a search field, and everything there is by group.
namespace AddMenu
{
	// Its top left corner goes to this place on the screen, or as close to it as it fits.
	// Only offers nodes that have an input or an output if a wire needs one.
	void open(const ImVec2& p_corner, bool p_needsInput = false, bool p_needsOutput = false);
	bool isOpen();
	// Call it once per frame. Returns what was chosen, or nullptr.
	NodeTypePointer draw();
}

#pragma once
#include <string>
#include <vector>
#include "ImGUI/imgui.h"

// Copies nodes as text, with their materials and code, so that they can also go into another scene.
namespace Clipboard
{
	std::string copy(const std::vector<int>& p_nodeIDs);
	// Adds the nodes with their middle at a position of the editor and returns their new IDs. There are none when the
	// text is something else.
	std::vector<int> paste(const std::string& p_text, const ImVec2& p_middle);
}
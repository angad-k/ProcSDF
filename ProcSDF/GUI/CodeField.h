#pragma once
#include <string>
#include <vector>
#include "ImGUI/imgui.h"

// A field for writing GLSL, with colors and line numbers.
namespace CodeField
{
	// Returns true whenever the code changes. The words get a color of their own. A line with a problem is marked, and
	// the first line is 1. Set p_mustFocus to let people type right away.
	bool draw(const std::string& p_label, std::string& p_code, const ImVec2& p_size, const std::vector<std::string>& p_words, int p_markedLine = 0, bool p_mustFocus = false);
}

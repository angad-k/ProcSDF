#pragma once
#include "ImGUI/imgui.h"

// The card that opens next to a color, with a palette and a field where people can pick any other color.
// Red, green and blue go from 0 to 1.
namespace ColorPicker
{
	ImU32 toColor(const float* p_color);
	// Open it with ImGui::OpenPopup. It points at the area that it is for. Returns whether the color changed.
	bool draw(const char* p_ID, const ImVec2& p_min, const ImVec2& p_max, float* p_color);
}

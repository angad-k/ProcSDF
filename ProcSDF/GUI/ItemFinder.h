#pragma once
#include <string>
#include "ImGUI/imgui.h"

// Knows where things are on the screen, so that tests can click on them like people do.
namespace ItemFinder
{
	// Forgets what was in the last frame. Call it before anything is drawn.
	void startFrame();
	// For what we draw ourselves. The widgets of ImGui are added by themselves, under what is written on them.
	void add(const std::string& p_label, const ImVec2& p_min, const ImVec2& p_max);
	// The places where something with this label can be seen, as a list in JSON. The label can also be the part after ##.
	std::string find(const std::string& p_label);
	// All labels that can be seen, one per line.
	std::string list();
}

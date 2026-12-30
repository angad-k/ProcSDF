#pragma once
#include "ImGUI/imgui.h"
#include "Common/parameter.h"

// The wave next to a parameter that makes it move, and the card where people choose how it does that.
// Call these in the ID scope of the parameter. The defaults tell a size from a place.
namespace MotionCard
{
	// Only the line of the wave. It moves to the right while the travel gets bigger, and is back where it was at 1.
	void paintWave(ImDrawList* p_drawList, const ImVec2& p_middle, const ImVec2& p_size, float p_travel, ImU32 p_color);
	// The button. A click starts a motion and opens the card, or closes it again.
	void drawWave(Parameter& p_parameter, const Parameter* p_default, float p_height);
	// Opens the card for one of the numbers. See MotionMaker for what an index is.
	void open(int p_index, bool p_isAxisChosen = false);
	int getFirstMoving(const Parameter& p_parameter);
	// Closes the card, whatever it is open for. Returns whether there was one.
	bool close();
	// Draws the card if it is open for this parameter. It points at this area.
	void draw(Parameter& p_parameter, const Parameter* p_default, const ImVec2& p_min, const ImVec2& p_max);
}

#pragma once
#include "ImGUI/imgui.h"

// The picture and everything on top of it: buttons for the camera, how far it is, and messages.
// Dragging the picture turns the camera, the right or middle button moves it sideways and the wheel moves it closer.
namespace PictureView
{
	// The pixel scale is how many pixels the screen has for every one that we lay out.
	void draw(const ImVec2& p_size, float p_pixelScale, float p_rounding, ImDrawFlags p_corners);
	// How big the picture should be in pixels.
	int getWidth();
	int getHeight();
}

#pragma once

// The bar at the top of the window: files, undo, and what to do with a scene.
namespace TopBar
{
	const float HEIGHT = 58.0f;
	// Draws it at the top of the window. Labels disappear when there isn't enough space for them.
	void draw(float p_width);
}

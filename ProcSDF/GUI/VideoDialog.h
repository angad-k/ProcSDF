#pragma once

// Asks for the shape and quality of a video, and then makes it out of one loop.
namespace VideoDialog
{
	// Whether this browser can make videos. The Windows app can't.
	bool isAvailable();
	void open();
	// Call it once per frame.
	void draw();
}
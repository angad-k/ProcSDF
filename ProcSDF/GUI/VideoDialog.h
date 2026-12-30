#pragma once

// Asks for the shape and quality of a video, and then makes it out of one loop.
namespace VideoDialog
{
	// Whether this browser can make videos. The Windows app can't.
	bool isAvailable();
	void open();
	bool isOpen();
	// Call it once per frame.
	void draw();

	// While it is open, the picture gets the shape of the video, so that people see what will be in it.
	void changePictureSize(int& p_width, int& p_height);

	// For the tests: every video from now on is tiny and quick to make.
	void makeTinyVideos();
}

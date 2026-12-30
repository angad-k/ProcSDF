#pragma once
#include <vector>

// Makes an MP4 file out of frames. The browser does the hard part of that (see web/video.js), so the Windows app can't.
class VideoFile
{
public:
	// web/video.js has the same list.
	enum class State
	{
		NOTHING,
		WORKING,
		DONE,
		FAILED
	};

	static bool isAvailable(int p_framesPerSecond);

	// The width and height have to be even. The file has all frames as many times as they should be repeated.
	static void start(int p_width, int p_height, int p_framesPerSecond, int p_frameCount, int p_repeats);
	// Whether it can take the next frame already. Otherwise too many of them would be in memory.
	static bool isReady();
	// Red, green, blue and alpha for every pixel, starting at the top left.
	static void addFrame(const std::vector<unsigned char>& p_pixels);
	static State getState();
	static void cancel();

	// For when it is done.
	static double getMegabytes();
	static void download();
};

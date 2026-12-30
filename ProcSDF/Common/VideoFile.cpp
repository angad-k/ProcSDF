#include "Common/VideoFile.h"
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>

EM_JS(int, isVideoAvailable, (int p_framesPerSecond), {
	return Module['video']['isAvailable'](p_framesPerSecond);
});
EM_JS(void, startVideo, (int p_width, int p_height, int p_framesPerSecond, int p_frameCount, int p_repeats), {
	Module['video']['start'](p_width, p_height, p_framesPerSecond, p_frameCount, p_repeats);
});
EM_JS(int, isVideoReady, (), {
	return Module['video']['isReady']();
});
EM_JS(void, addVideoFrame, (const unsigned char* p_planes, int p_size), {
	Module['video']['addFrame'](HEAPU8.slice(p_planes, p_planes + p_size));
});
EM_JS(int, getVideoState, (), {
	return Module['video']['getState']();
});
EM_JS(void, cancelVideo, (), {
	Module['video']['cancel']();
});
EM_JS(double, getVideoSize, (), {
	return Module['video']['getFile']().size;
});
EM_JS(void, downloadVideo, (), {
	Module['downloadFile']('loop.mp4', Module['video']['getFile']());
});

// Videos keep the brightness of every pixel, but only one color for four of them (I420 with the limited range of BT.709).
// All of this is multiplied by 65536, because whole numbers are faster.
static std::vector<unsigned char> toPlanes(const std::vector<unsigned char>& p_pixels, int p_width, int p_height)
{
	const size_t l_size = (size_t)p_width * p_height;
	std::vector<unsigned char> l_planes(l_size + l_size / 2);
	size_t l_block = l_size;
	for (int y = 0; y < p_height; y += 2)
	{
		for (int x = 0; x < p_width; x += 2)
		{
			int l_red = 0, l_green = 0, l_blue = 0;
			for (int i = 0; i < 4; i++)
			{
				const size_t l_pixel = (size_t)(y + i / 2) * p_width + x + i % 2;
				const unsigned char* l_color = &p_pixels[l_pixel * 4];
				l_planes[l_pixel] = (unsigned char)((11966 * l_color[0] + 40254 * l_color[1] + 4064 * l_color[2] + (16 << 16) + (1 << 15)) >> 16);
				l_red += l_color[0];
				l_green += l_color[1];
				l_blue += l_color[2];
			}
			const int l_middle = (128 << 18) + (1 << 17);
			l_planes[l_block] = (unsigned char)((28785 * l_blue - 6596 * l_red - 22189 * l_green + l_middle) >> 18);
			l_planes[l_block + l_size / 4] = (unsigned char)((28784 * l_red - 26145 * l_green - 2639 * l_blue + l_middle) >> 18);
			l_block++;
		}
	}
	return l_planes;
}

static int s_width = 0;
static int s_height = 0;

bool VideoFile::isAvailable(int p_framesPerSecond)
{
	return isVideoAvailable(p_framesPerSecond);
}

void VideoFile::start(int p_width, int p_height, int p_framesPerSecond, int p_frameCount, int p_repeats)
{
	s_width = p_width;
	s_height = p_height;
	startVideo(p_width, p_height, p_framesPerSecond, p_frameCount, p_repeats);
}

bool VideoFile::isReady()
{
	return isVideoReady();
}

void VideoFile::addFrame(const std::vector<unsigned char>& p_pixels)
{
	const std::vector<unsigned char> l_planes = toPlanes(p_pixels, s_width, s_height);
	addVideoFrame(l_planes.data(), (int)l_planes.size());
}

VideoFile::State VideoFile::getState()
{
	return (State)getVideoState();
}

void VideoFile::cancel()
{
	cancelVideo();
}

double VideoFile::getMegabytes()
{
	return getVideoSize() / 1.0e6;
}

void VideoFile::download()
{
	downloadVideo();
}

#else

bool VideoFile::isAvailable(int)
{
	return false;
}

void VideoFile::start(int, int, int, int, int) {}

bool VideoFile::isReady()
{
	return false;
}

void VideoFile::addFrame(const std::vector<unsigned char>&) {}

VideoFile::State VideoFile::getState()
{
	return State::NOTHING;
}

void VideoFile::cancel() {}

double VideoFile::getMegabytes()
{
	return 0.0;
}

void VideoFile::download() {}
#endif

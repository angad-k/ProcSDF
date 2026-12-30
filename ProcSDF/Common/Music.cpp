#include "Common/Music.h"
#include <algorithm>
#include <iterator>
#include <vector>
#include "Common/DemoBeat.h"
#include "Common/Timeline.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"
#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>

EM_JS(int, canPlayMusic, (), {
	return Module['music']['isAvailable']();
});
EM_JS(int, getMusicSource, (), {
	return Module['music']['getSource']();
});
EM_JS(void, chooseMusicSource, (int p_source), {
	Module['music']['chooseSource'](p_source);
});
EM_JS(void, allowMusic, (), {
	Module['music']['allowSound']();
});
EM_JS(void, setMusicPlaying, (int p_isPlaying, int p_isAudible), {
	Module['music']['setPlaying'](Boolean(p_isPlaying), Boolean(p_isAudible));
});
EM_JS(void, readMusicLevels, (float* p_levels), {
	HEAPF32.set(Module['music']['readLevels'](), p_levels >> 2);
});
EM_JS(void, setBeatSound, (const float* p_samples, int p_count, int p_samplesPerSecond), {
	Module['music']['setBeat'](HEAPF32.slice(p_samples >> 2, (p_samples >> 2) + p_count), p_samplesPerSecond);
});
EM_JS(int, startBeat, (float p_moment), {
	return Module['music']['startBeat'](p_moment);
});
EM_JS(void, stopBeat, (), {
	Module['music']['stopBeat']();
});
EM_JS(float, getBeatMoment, (), {
	return Module['music']['getBeatMoment']();
});
#else
static int canPlayMusic() { return 0; }
static int getMusicSource() { return 0; }
static void chooseMusicSource(int) {}
static void allowMusic() {}
static void setMusicPlaying(int, int) {}
static void readMusicLevels(float*) {}
static void setBeatSound(const float*, int, int) {}
static int startBeat(float) { return 0; }
static void stopBeat() {}
static float getBeatMoment() { return 0.0f; }
#endif

static const int SAMPLES_PER_SECOND = 44100;

float Music::s_pretended = -1.0f;
static float s_levels[3] = { 0.0f, 0.0f, 0.0f };
static bool s_isLive = false;
static bool s_isBeatAudible = false;
static bool s_isFileAudible = true;

// People would hear every small difference between the time of the loop and that of the sound, so while the beat plays, the
// loop follows the sound.
static void playBeat(bool p_isPlaying)
{
	static bool s_isOn = false;
	static float s_lastLength = 0.0f, s_soundLength = 0.0f, s_expectedMoment = 0.0f;
	const float l_length = Timeline::getLength();
	// While someone drags the length, it would have to be made again for every frame.
	const bool l_isSteady = l_length == s_lastLength;
	s_lastLength = l_length;
	if (!p_isPlaying || !l_isSteady)
	{
		if (s_isOn)
		{
			stopBeat();
			s_isOn = false;
		}
		return;
	}
	if (s_soundLength != l_length)
	{
		const std::vector<float> l_sound = DemoBeat::makeSound(l_length, SAMPLES_PER_SECOND);
		setBeatSound(l_sound.data(), (int)l_sound.size(), SAMPLES_PER_SECOND);
		s_soundLength = l_length;
		s_isOn = false;
	}
	if (!s_isOn || Timeline::getMoment() != s_expectedMoment)
	{
		// It just started, or someone went to another moment. The browser can need a while until sound comes out.
		s_isOn = startBeat(Timeline::getMoment());
	}
	if (s_isOn)
	{
		Timeline::setMoment(getBeatMoment());
		Timeline::hold();
		s_expectedMoment = Timeline::getMoment();
	}
}

void Music::update(bool p_isBeatOnly)
{
	const bool l_hasMusic = Scene::getSingleton()->hasMusic();
	if (!l_hasMusic && getSource() == Source::MICROPHONE)
	{
		// Nobody likes a page that keeps listening.
		chooseSource(Source::BEAT);
	}
	const Source l_source = getSource();
	const bool l_isPlaying = l_hasMusic && Timeline::isPlaying() && !p_isBeatOnly;
	s_isLive = l_source != Source::BEAT && !p_isBeatOnly;
	setMusicPlaying(l_isPlaying && s_isLive, s_isFileAudible);
	// A picture that is being saved takes a few frames, and all of them have to be of the same moment.
	if (l_isPlaying && s_isLive && !Timeline::isHeld() && !Renderer::getSingleton()->isExporting())
	{
		readMusicLevels(s_levels);
	}
	playBeat(l_isPlaying && !s_isLive && s_isBeatAudible && !Timeline::isHeld());
}

void Music::reset()
{
	s_isBeatAudible = false;
	s_isFileAudible = true;
	chooseMusicSource((int)Source::BEAT);
}

float Music::getLevel(int p_band)
{
	if (s_pretended >= 0.0f)
	{
		return s_pretended;
	}
	return s_isLive ? s_levels[p_band] : DemoBeat::getLevel(p_band, Timeline::getMoment(), Timeline::getLength());
}

bool Music::isLive()
{
	return s_isLive;
}

void Music::setLevel(float p_level)
{
	std::fill(std::begin(s_levels), std::end(s_levels), p_level);
}

bool Music::canPlay()
{
	return canPlayMusic();
}

Music::Source Music::getSource()
{
	return (Source)getMusicSource();
}

void Music::chooseSource(Source p_source)
{
	chooseMusicSource((int)p_source);
}

bool Music::isAudible()
{
	return getSource() == Source::BEAT ? s_isBeatAudible : getSource() == Source::FILE && s_isFileAudible;
}

void Music::setAudible(bool p_isAudible)
{
	(getSource() == Source::BEAT ? s_isBeatAudible : s_isFileAudible) = p_isAudible;
	if (p_isAudible)
	{
		allowMusic();
	}
}

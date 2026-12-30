#pragma once

// What numbers follow when they move to the music. The browser plays and listens (see web/music.js). Without that, and for
// everyone who just opened a scene, there is a demo beat that nobody hears.
// The bands are 0 for the bass, 1 for the middle and 2 for the treble.
class Music
{
	friend class PretendedMusic;
	static float s_pretended;
public:
	// web/music.js has the same list.
	enum class Source
	{
		BEAT,
		FILE,
		MICROPHONE
	};

	// Call it before the time passes. With only the beat, nothing plays and files and the microphone don't count.
	static void update(bool p_isBeatOnly);
	// Goes back to the silent beat, for when another scene opens.
	static void reset();

	// How loud a band is right now, from 0 to 1.
	static float getLevel(int p_band);
	// Whether it comes from a file or the microphone. Then nobody knows what the rest of the loop will be like.
	static bool isLive();
	// Pretends that everything is this loud for as long as the time is held.
	static void setLevel(float p_level);

	// False on Windows.
	static bool canPlay();
	static Source getSource();
	// Asks for a file or the microphone first, and stays with the last one if nothing comes out of that.
	static void chooseSource(Source p_source);
	static bool isAudible();
	static void setAudible(bool p_isAudible);
};

// Everything is this loud for as long as it exists, for instance to find out how big something can get.
class PretendedMusic
{
public:
	explicit PretendedMusic(float p_level)
	{
		Music::s_pretended = p_level;
	}
	~PretendedMusic()
	{
		Music::s_pretended = -1.0f;
	}
	PretendedMusic(const PretendedMusic&) = delete;
	PretendedMusic& operator=(const PretendedMusic&) = delete;
};

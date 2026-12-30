#pragma once

// The clock for everything that moves by itself. A loop goes from 0 to 1 and then starts over.
class Timeline
{
private:
	static float s_moment;
	static float s_length;
	static bool s_isPlaying;
	static bool s_isHeld;
public:
	static constexpr float DEFAULT_LENGTH = 6.0f;
	static constexpr float MINIMUM_LENGTH = 1.0f;
	static constexpr float MAXIMUM_LENGTH = 60.0f;

	static float getMoment()
	{
		return s_moment;
	}
	static void setMoment(float p_moment);

	// How many seconds a loop takes. Part of the scene.
	static float getLength()
	{
		return s_length;
	}
	static void setLength(float p_seconds);

	static bool isPlaying()
	{
		return s_isPlaying;
	}
	static void setPlaying(bool p_isPlaying)
	{
		s_isPlaying = p_isPlaying;
	}

	// Keeps time from passing before the next frame, for instance while someone drags something that moves.
	static void hold()
	{
		s_isHeld = true;
	}
	static bool isHeld()
	{
		return s_isHeld;
	}

	// Lets time pass, unless it is paused or held.
	static void advance(double p_seconds);
};

// Pretends that it is another moment for as long as it exists, for instance to draw one frame of a video.
class OtherMoment
{
	const float m_moment;
public:
	explicit OtherMoment(float p_moment) : m_moment(Timeline::getMoment())
	{
		Timeline::setMoment(p_moment);
	}
	~OtherMoment()
	{
		Timeline::setMoment(m_moment);
	}
	OtherMoment(const OtherMoment&) = delete;
	OtherMoment& operator=(const OtherMoment&) = delete;
};

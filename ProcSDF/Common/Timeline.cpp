#include "Common/Timeline.h"
#include <algorithm>
#include <cmath>

float Timeline::s_moment = 0.0f;
float Timeline::s_length = Timeline::DEFAULT_LENGTH;
bool Timeline::s_isPlaying = true;
bool Timeline::s_isHeld = false;

void Timeline::setMoment(float p_moment)
{
	s_moment = p_moment - std::floor(p_moment);
}

void Timeline::setLength(float p_seconds)
{
	s_length = std::min(std::max(p_seconds, MINIMUM_LENGTH), MAXIMUM_LENGTH);
}

void Timeline::advance(double p_seconds)
{
	if (s_isPlaying && !s_isHeld)
	{
		setMoment(s_moment + (float)(p_seconds / s_length));
	}
	s_isHeld = false;
}

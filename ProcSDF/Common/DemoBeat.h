#pragma once
#include <vector>

// A short piece of music that we make ourselves. It fits into a loop a whole number of times, so that it never jumps.
namespace DemoBeat
{
	// How loud the bass (0), the middle (1) or the treble (2) is at a moment of the loop, from 0 to 1.
	float getLevel(int p_band, float p_moment, float p_loopSeconds);
	// What the whole loop sounds like, from -1 to 1.
	std::vector<float> makeSound(float p_loopSeconds, int p_samplesPerSecond);
}

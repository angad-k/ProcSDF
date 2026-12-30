#include "Common/DemoBeat.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

static const float FULL_TURN = 6.28318531f;
static const float BEATS_PER_MINUTE = 112.0f;
static const int BEATS_PER_BAR = 4;

struct Hit
{
	// Where it is in a bar.
	float m_beat;
	float m_strength;
};
// The drum, the claps with a melody, and the hi-hat.
static const std::vector<Hit> HITS[3] = {
	{ { 0.0f, 1.0f }, { 1.5f, 0.6f }, { 2.0f, 1.0f }, { 2.75f, 0.45f } },
	{ { 0.0f, 0.4f }, { 0.5f, 0.45f }, { 1.0f, 1.0f }, { 1.5f, 0.5f }, { 2.5f, 0.6f }, { 3.0f, 1.0f }, { 3.5f, 0.5f } },
	{ { 0.0f, 0.4f }, { 0.5f, 1.0f }, { 1.0f, 0.4f }, { 1.5f, 1.0f }, { 2.0f, 0.4f }, { 2.5f, 1.0f }, { 3.0f, 0.4f }, { 3.5f, 1.0f }, { 3.75f, 0.6f } },
};

// Whole bars, or half of one for very short loops, as close as possible to the usual speed.
static int getBeatCount(float p_loopSeconds)
{
	const float l_wanted = p_loopSeconds * BEATS_PER_MINUTE / 60.0f;
	const int l_bars = (int)(l_wanted / BEATS_PER_BAR);
	int l_best = BEATS_PER_BAR / 2;
	for (const int l_count : { l_bars * BEATS_PER_BAR, (l_bars + 1) * BEATS_PER_BAR })
	{
		if (l_count > 0 && std::fabs(std::log(l_count / l_wanted)) < std::fabs(std::log(l_best / l_wanted)))
		{
			l_best = l_count;
		}
	}
	return l_best;
}

float DemoBeat::getLevel(int p_band, float p_moment, float p_loopSeconds)
{
	// It rises just before a hit, so that it is at the top when people hear it.
	const float l_attack = 0.05f;
	static const float s_decays[3] = { 0.18f, 0.14f, 0.08f };
	const int l_count = getBeatCount(p_loopSeconds), l_bar = std::min(l_count, BEATS_PER_BAR);
	const float l_beatSeconds = p_loopSeconds / l_count;
	const float l_beat = std::fmod((p_moment - std::floor(p_moment)) * l_count, (float)l_bar);
	float l_level = 0.0f;
	for (const Hit& l_hit : HITS[p_band])
	{
		if (l_hit.m_beat >= l_bar)
		{
			continue;
		}
		float l_seconds = (l_beat - l_hit.m_beat) * l_beatSeconds;
		const float l_barSeconds = l_bar * l_beatSeconds;
		l_seconds -= l_barSeconds * std::floor((l_seconds + l_attack) / l_barSeconds);
		const float l_rise = std::min(std::max(1.0f + l_seconds / l_attack, 0.0f), 1.0f);
		l_level = std::max(l_level, l_hit.m_strength * (l_seconds < 0.0f ? l_rise * l_rise * (3.0f - 2.0f * l_rise) : std::exp(-l_seconds / s_decays[p_band])));
	}
	return l_level;
}

// SOUND

static float makeNoise()
{
	static uint32_t s_state = 1;
	s_state = s_state * 1664525u + 1013904223u;
	return (float)(s_state >> 8) / 8388608.0f - 1.0f;
}

// One hit of the drum, the claps or the hi-hat, on top of what is there. What goes on after the end comes back at the start.
static void addHit(std::vector<float>& p_sound, size_t p_start, int p_samplesPerSecond, int p_band, float p_strength, float p_note)
{
	const size_t l_length = std::min((size_t)(0.9f * p_samplesPerSecond), p_sound.size());
	const bool l_isClap = p_band == 1 && p_strength == 1.0f;
	float l_lastNoise = 0.0f, l_softNoise = 0.0f;
	for (size_t i = 0; i < l_length; i++)
	{
		const float l_time = (float)i / p_samplesPerSecond, l_start = std::min(l_time / 0.003f, 1.0f);
		float l_sample = 0.0f;
		if (p_band == 0)
		{
			// Its tone falls quickly, like the skin of a drum. The other one is a bass.
			l_sample = 0.75f * std::exp(-l_time / 0.16f) * std::sin(FULL_TURN * (48.0f * l_time + 4.0f * (1.0f - std::exp(-30.0f * l_time))))
				+ 0.16f * std::exp(-l_time / 0.25f) * std::sin(FULL_TURN * 0.5f * p_note * l_time);
		}
		else
		{
			const float l_noise = makeNoise();
			l_softNoise += 0.35f * (l_noise - l_softNoise);
			if (p_band == 1)
			{
				l_sample = 0.17f * std::exp(-l_time / 0.2f) * (std::sin(FULL_TURN * p_note * l_time) + 0.35f * std::exp(-l_time / 0.06f) * std::sin(FULL_TURN * 2.0f * p_note * l_time));
				l_sample += l_isClap ? 0.4f * std::exp(-l_time / 0.06f) * l_softNoise : 0.0f;
			}
			else
			{
				l_sample = 0.1f * std::exp(-l_time / 0.03f) * (l_noise - l_lastNoise);
			}
			l_lastNoise = l_noise;
		}
		p_sound[(p_start + i) % p_sound.size()] += p_strength * l_start * l_sample;
	}
}

std::vector<float> DemoBeat::makeSound(float p_loopSeconds, int p_samplesPerSecond)
{
	// A, F, C and G, one per bar. Fifths and octaves fit to all of them.
	static const float s_roots[4] = { 220.0f, 174.61f, 261.63f, 196.0f };
	static const float s_steps[4] = { 1.0f, 1.5f, 2.0f, 3.0f };
	std::vector<float> l_sound((size_t)std::lround(p_loopSeconds * p_samplesPerSecond));
	const int l_count = getBeatCount(p_loopSeconds);
	for (int l_first = 0; l_first < l_count; l_first += BEATS_PER_BAR)
	{
		const float l_root = s_roots[l_first / BEATS_PER_BAR % 4];
		for (int l_band = 0; l_band < 3; l_band++)
		{
			for (size_t i = 0; i < HITS[l_band].size(); i++)
			{
				const Hit& l_hit = HITS[l_band][i];
				const float l_part = (l_first + l_hit.m_beat) / l_count;
				if (l_part < 1.0f)
				{
					addHit(l_sound, (size_t)(l_part * l_sound.size()), p_samplesPerSecond, l_band, l_hit.m_strength, l_band == 1 ? l_root * s_steps[i * 3 % 4] : l_root * 0.5f);
				}
			}
		}
	}
	for (float& l_sample : l_sound)
	{
		l_sample = std::tanh(l_sample);
	}
	return l_sound;
}

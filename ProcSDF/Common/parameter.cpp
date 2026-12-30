#include "Common/parameter.h"
#include <algorithm>
#include <cmath>
#include "Common/DemoBeat.h"
#include "Common/Music.h"
#include "Common/Timeline.h"

static const float FULL_TURN = 6.28318531f;
static const char* const KIND_NAMES[(int)Motion::Kind::COUNT] = { "none", "swing", "spin", "bounce", "drift", "pulse", "bass", "middle", "treble" };

// Waves that all fit in a whole number of times, so that they end where they started. Together they turn around six
// times, always somewhere else. The numbers at the end make it go from 0 to 1.
static float getDrift(float p_phase)
{
	const auto l_wave = [p_phase](float p_repeats, float p_start) {
		return std::sin(FULL_TURN * (p_repeats * p_phase + p_start));
	};
	const float l_sum = l_wave(1.0f, 0.7f) + 0.75f * l_wave(2.0f, 0.93f) + 0.55f * l_wave(3.0f, 0.315f) + 0.22f * l_wave(5.0f, 0.08f);
	return std::min(std::max((l_sum + 1.39465f) * 0.268046f, 0.0f), 1.0f);
}

static float getPulse(float p_phase)
{
	const float l_beat = 0.2f;
	if (p_phase < l_beat)
	{
		const float l_part = p_phase / l_beat;
		return l_part * l_part * (3.0f - 2.0f * l_part);
	}
	// Falls quickly at first, and has all the time that is left to come to rest.
	const float l_part = (p_phase - l_beat) / (1.0f - l_beat);
	const float l_rest = 1.0f - l_part;
	return l_rest * l_rest * l_rest * (1.0f + 3.0f * l_part);
}

float Motion::getProgress(float p_moment) const
{
	const float l_position = p_moment * m_repeats + m_offset;
	const float l_phase = l_position - std::floor(l_position);
	switch (m_kind)
	{
	case Kind::SWING:
		return 0.5f - 0.5f * std::cos(l_phase * FULL_TURN);
	case Kind::SPIN:
		return l_phase;
	case Kind::BOUNCE:
		return 1.0f - (2.0f * l_phase - 1.0f) * (2.0f * l_phase - 1.0f);
	case Kind::DRIFT:
		return getDrift(l_phase);
	case Kind::PULSE:
		return getPulse(l_phase);
	case Kind::BASS:
	case Kind::MIDDLE:
	case Kind::TREBLE:
		return DemoBeat::getLevel(getBand(), p_moment, Timeline::getLength());
	default:
		return 0.0f;
	}
}

float Motion::getProgress() const
{
	return isMusic() ? Music::getLevel(getBand()) : getProgress(Timeline::getMoment());
}

float Motion::findMoment(float p_progress, float p_closeTo) const
{
	// Every repeat has the same places, so half of one to both sides is enough.
	const int l_steps = 512;
	float l_best = p_closeTo, l_smallest = 2.0f;
	for (int i = 0; i < l_steps; i++)
	{
		// Goes to both sides in turns, so that it finds the closest one first.
		const float l_moment = p_closeTo + (i % 2 ? -0.5f : 0.5f) * (float)((i + 1) / 2) / (0.5f * l_steps) / m_repeats;
		const float l_difference = std::fabs(getProgress(l_moment) - p_progress);
		if (l_difference < l_smallest - 0.002f)
		{
			l_smallest = l_difference;
			l_best = l_moment;
		}
	}
	return l_best;
}

const char* Motion::getName(Kind p_kind)
{
	return KIND_NAMES[(int)p_kind];
}

Motion::Kind Motion::findKind(const std::string& p_name)
{
	const auto l_name = std::find(std::begin(KIND_NAMES), std::end(KIND_NAMES), p_name);
	return l_name == std::end(KIND_NAMES) ? Kind::NONE : (Kind)(l_name - std::begin(KIND_NAMES));
}

float Number::get() const
{
	return isMoving() ? m_motion.getValue() : m_value;
}

Parameter Parameter::number(const std::string& p_key, const std::string& p_label, float p_value, float p_min, float p_max, float p_speed)
{
	Parameter l_parameter;
	l_parameter.m_key = p_key;
	l_parameter.m_label = p_label;
	l_parameter.m_numbers = { Number(p_value) };
	l_parameter.m_min = p_min;
	l_parameter.m_max = p_max;
	l_parameter.m_speed = p_speed;
	return l_parameter;
}

Parameter Parameter::whole(const std::string& p_key, const std::string& p_label, int p_value, int p_min, int p_max)
{
	Parameter l_parameter = number(p_key, p_label, (float)p_value, (float)p_min, (float)p_max, 0.1f);
	l_parameter.m_type = Type::WHOLE;
	return l_parameter;
}

Parameter Parameter::toggle(const std::string& p_key, const std::string& p_label, bool p_value)
{
	Parameter l_parameter = number(p_key, p_label, p_value ? 1.0f : 0.0f, 0.0f, 1.0f);
	l_parameter.m_type = Type::SWITCH;
	return l_parameter;
}

Parameter Parameter::angle(const std::string& p_key, const std::string& p_label, float p_degrees)
{
	Parameter l_parameter = number(p_key, p_label, p_degrees, 0.0f, 0.0f, 0.5f);
	l_parameter.m_type = Type::ANGLE;
	return l_parameter;
}

Parameter Parameter::vector(const std::string& p_key, const std::string& p_label, float p_x, float p_y, float p_z)
{
	Parameter l_parameter = number(p_key, p_label, 0.0f);
	l_parameter.m_type = Type::VECTOR;
	l_parameter.m_numbers = { Number(p_x), Number(p_y), Number(p_z) };
	return l_parameter;
}

Parameter Parameter::color(const std::string& p_key, const std::string& p_label, float p_red, float p_green, float p_blue)
{
	Parameter l_parameter = vector(p_key, p_label, p_red, p_green, p_blue);
	l_parameter.m_type = Type::COLOR;
	l_parameter.m_max = 1.0f;
	return l_parameter;
}

Parameter Parameter::describe(const std::string& p_description) const
{
	Parameter l_parameter = *this;
	l_parameter.m_description = p_description;
	return l_parameter;
}

bool Parameter::isMoving() const
{
	return std::any_of(m_numbers.begin(), m_numbers.end(), [](const Number& p_number) { return p_number.isMoving(); });
}

bool Parameter::hasSameValue(const Parameter& p_other) const
{
	return std::equal(m_numbers.begin(), m_numbers.end(), p_other.m_numbers.begin(), p_other.m_numbers.end(), [](const Number& p_a, const Number& p_b) {
		const Motion& l_a = p_a.m_motion;
		const Motion& l_b = p_b.m_motion;
		return p_a.m_value == p_b.m_value && l_a.m_kind == l_b.m_kind && (!p_a.isMoving()
			|| (l_a.m_from == l_b.m_from && l_a.m_to == l_b.m_to && l_a.m_repeats == l_b.m_repeats && l_a.m_offset == l_b.m_offset));
	});
}

Uniform Parameter::getUniform(const std::string& p_name) const
{
	if (m_numbers.size() == 3)
	{
		return Uniform(p_name, m_numbers[0].get(), m_numbers[1].get(), m_numbers[2].get());
	}
	const float l_value = m_numbers[0].get();
	if (m_type == Type::ANGLE)
	{
		const float l_radians = l_value * FULL_TURN / 360.0f;
		return Uniform(p_name, std::cos(l_radians), std::sin(l_radians));
	}
	return Uniform(p_name, m_type == Type::WHOLE ? std::round(l_value) : l_value);
}

Parameter* findParameter(std::vector<Parameter>& p_parameters, const std::string& p_key)
{
	for (Parameter& l_parameter : p_parameters)
	{
		if (l_parameter.m_key == p_key)
		{
			return &l_parameter;
		}
	}
	return nullptr;
}

std::vector<Parameter> takeOverValues(const std::vector<Parameter>& p_new, const std::vector<Parameter>& p_old, const std::vector<Parameter>& p_oldDefaults)
{
	std::vector<Parameter> l_result = p_new, l_old = p_old, l_defaults = p_oldDefaults;
	for (Parameter& l_parameter : l_result)
	{
		const Parameter* l_before = findParameter(l_old, l_parameter.m_key);
		const Parameter* l_default = findParameter(l_defaults, l_parameter.m_key);
		if (l_before && l_before->m_numbers.size() == l_parameter.m_numbers.size() && !(l_default && l_before->hasSameValue(*l_default)))
		{
			l_parameter.m_numbers = l_before->m_numbers;
		}
	}
	return l_result;
}

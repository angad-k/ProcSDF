#include "Common/parameter.h"
#include <algorithm>
#include <cmath>
#include "Common/Timeline.h"

static const float FULL_TURN = 6.28318531f;
static const char* const KIND_NAMES[(int)Motion::Kind::COUNT] = { "none", "swing", "spin", "bounce", "drift" };

float Motion::getProgress(float p_moment) const
{
	const float l_position = p_moment * m_repeats + m_offset;
	const float l_phase = l_position - std::floor(l_position);
	const float l_turn = l_phase * FULL_TURN;
	switch (m_kind)
	{
	case Kind::SWING:
		return 0.5f - 0.5f * std::cos(l_turn);
	case Kind::SPIN:
		return l_phase;
	case Kind::BOUNCE:
		return 1.0f - (2.0f * l_phase - 1.0f) * (2.0f * l_phase - 1.0f);
	case Kind::DRIFT:
		// Waves that all fit in a whole number of times, so that they end where they started.
		return 0.5f + 0.25f * std::sin(l_turn + 1.3f) + 0.15f * std::sin(2.0f * l_turn + 4.1f) + 0.1f * std::sin(3.0f * l_turn + 2.7f);
	default:
		return 0.0f;
	}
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
	return isMoving()
		? m_motion.m_from + (m_motion.m_to - m_motion.m_from) * m_motion.getProgress(Timeline::getMoment())
		: m_value;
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

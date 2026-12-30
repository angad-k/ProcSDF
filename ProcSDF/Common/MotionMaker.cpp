#include "Common/MotionMaker.h"
#include <algorithm>
#include <cmath>
#include "Common/Palette.h"
#include "Common/Timeline.h"
#include "Scene/Scene.h"

typedef Motion::Kind Kind;
typedef MotionMaker::Choice Choice;

static const float QUARTER = 0.25f, THIRD = 1.0f / 3.0f;

bool MotionMaker::canMove(const Parameter& p_parameter)
{
	return p_parameter.m_type != Parameter::Type::WHOLE && p_parameter.m_type != Parameter::Type::SWITCH;
}

// Whether a vector says where something is. The other ones are sizes, and those start out bigger than 0 on every side.
static bool isPlace(const Parameter& p_parameter, const Parameter* p_default)
{
	const std::vector<Number>& l_numbers = p_default ? p_default->m_numbers : p_parameter.m_numbers;
	return p_parameter.m_type == Parameter::Type::VECTOR && std::any_of(l_numbers.begin(), l_numbers.end(), [](const Number& p_number) { return p_number.m_value <= 0.0f; });
}

// CHOICES

std::vector<Choice> MotionMaker::getChoices(const Parameter& p_parameter, const Parameter* p_default)
{
	if (p_parameter.m_type == Parameter::Type::ANGLE)
	{
		return { Choice::SWING, Choice::SPIN, Choice::BOUNCE, Choice::DRIFT };
	}
	if (p_parameter.m_type == Parameter::Type::COLOR)
	{
		return { Choice::SWING, Choice::RAINBOW, Choice::PULSE, Choice::DRIFT };
	}
	if (isPlace(p_parameter, p_default))
	{
		return { Choice::SWING, Choice::CIRCLE, Choice::BOUNCE, Choice::DRIFT, Choice::FLOW };
	}
	return { Choice::SWING, Choice::PULSE, Choice::BOUNCE, Choice::DRIFT };
}

Choice MotionMaker::getFirstChoice(const Parameter& p_parameter)
{
	return p_parameter.m_type == Parameter::Type::ANGLE ? Choice::SPIN : Choice::SWING;
}

int MotionMaker::getBestIndex(const Parameter& p_parameter, const Parameter* p_default, Choice p_choice)
{
	if (p_parameter.m_type != Parameter::Type::VECTOR)
	{
		return 0;
	}
	return p_choice == Choice::BOUNCE || p_choice == Choice::MUSIC || !isPlace(p_parameter, p_default) ? 1 : 0;
}

// How far apart two motions are, up to half of a repeat. 1 when they don't belong together at all.
static float getDistance(const Motion& p_a, const Motion& p_b)
{
	if (p_a.m_kind != p_b.m_kind || p_a.m_repeats != p_b.m_repeats)
	{
		return 1.0f;
	}
	const float l_difference = p_a.m_offset - p_b.m_offset;
	return std::fabs(l_difference - std::round(l_difference));
}

// The first other axis that swings a quarter ahead or behind.
static int findQuarter(const Parameter& p_parameter, int p_index)
{
	const std::vector<Number>& l_numbers = p_parameter.m_numbers;
	for (int i = 0; i < (int)l_numbers.size(); i++)
	{
		if (i != p_index && l_numbers[p_index].m_motion.m_kind == Kind::SWING && std::fabs(getDistance(l_numbers[p_index].m_motion, l_numbers[i].m_motion) - QUARTER) < 0.002f)
		{
			return i;
		}
	}
	return -1;
}

std::vector<int> MotionMaker::getGroup(const Parameter& p_parameter, int p_index)
{
	const std::vector<Number>& l_numbers = p_parameter.m_numbers;
	if (p_parameter.m_type == Parameter::Type::COLOR)
	{
		return { 0, 1, 2 };
	}
	if (p_parameter.m_type == Parameter::Type::VECTOR)
	{
		const int l_partner = findQuarter(p_parameter, p_index), l_next = (p_index + 1) % 3, l_last = (p_index + 2) % 3;
		if (l_partner >= 0 && findQuarter(p_parameter, l_partner) == p_index)
		{
			return { p_index, l_partner };
		}
		const auto l_isThird = [&](int p_a, int p_b) { return std::fabs(getDistance(l_numbers[p_a].m_motion, l_numbers[p_b].m_motion) - THIRD) < 0.002f; };
		if (l_numbers[p_index].m_motion.m_kind == Kind::DRIFT && l_isThird(p_index, l_next) && l_isThird(l_next, l_last) && l_isThird(l_last, p_index))
		{
			return { p_index, l_next, l_last };
		}
	}
	return { p_index };
}

Choice MotionMaker::getChoice(const Parameter& p_parameter, int p_index)
{
	const Motion& l_motion = p_parameter.m_numbers[p_index].m_motion;
	if (l_motion.isMusic())
	{
		return Choice::MUSIC;
	}
	switch (l_motion.m_kind)
	{
	case Kind::NONE:
		return Choice::NONE;
	case Kind::SWING:
		if (p_parameter.m_type == Parameter::Type::COLOR)
		{
			return p_parameter.m_numbers[1].m_motion.m_offset == l_motion.m_offset ? Choice::SWING : Choice::RAINBOW;
		}
		return getGroup(p_parameter, p_index).size() > 1 ? Choice::CIRCLE : Choice::SWING;
	case Kind::SPIN:
		return p_parameter.m_type == Parameter::Type::ANGLE ? Choice::SPIN : Choice::FLOW;
	case Kind::BOUNCE:
		return Choice::BOUNCE;
	case Kind::DRIFT:
		return Choice::DRIFT;
	default:
		return Choice::PULSE;
	}
}

static Kind getKind(Choice p_choice)
{
	switch (p_choice)
	{
	case Choice::SPIN:
	case Choice::FLOW:
		return Kind::SPIN;
	case Choice::BOUNCE:
		return Kind::BOUNCE;
	case Choice::DRIFT:
		return Kind::DRIFT;
	case Choice::PULSE:
		return Kind::PULSE;
	case Choice::MUSIC:
		return Kind::BASS;
	default:
		return Kind::SWING;
	}
}

// ENDS

// Whole steps look nicer than what comes out of a calculation.
static float roundToStep(float p_value, const Parameter& p_parameter)
{
	const double l_step = std::max(p_parameter.m_speed, 0.001f);
	return (float)(std::round(std::round(p_value / l_step) * l_step * 1e4) / 1e4);
}

// From here to a bit more, or to a bit less if there is no room.
static void setGrowing(Motion& p_motion, const Parameter& p_parameter, float p_value, float p_amount)
{
	const float l_away = p_value < 0.0f ? -p_amount : p_amount;
	p_motion.m_from = p_value;
	p_motion.m_to = roundToStep(p_value + l_away, p_parameter);
	if (p_parameter.hasLimits() && (p_motion.m_to < p_parameter.m_min || p_motion.m_to > p_parameter.m_max))
	{
		p_motion.m_to = std::min(std::max(roundToStep(p_value - l_away, p_parameter), p_parameter.m_min), p_parameter.m_max);
	}
}

static void setAround(Motion& p_motion, const Parameter& p_parameter, float p_value, float p_amount)
{
	p_motion.m_from = roundToStep(p_value - p_amount, p_parameter);
	p_motion.m_to = roundToStep(p_value + p_amount, p_parameter);
	if (p_parameter.hasLimits())
	{
		p_motion.m_from = std::min(std::max(p_motion.m_from, p_parameter.m_min), p_parameter.m_max);
		p_motion.m_to = std::min(std::max(p_motion.m_to, p_parameter.m_min), p_parameter.m_max);
	}
}

static void setSizeEnds(Motion& p_motion, const Parameter& p_parameter, float p_value)
{
	const float l_range = p_parameter.m_max - p_parameter.m_min, l_size = std::fabs(p_value);
	if (p_parameter.hasLimits() && p_parameter.m_min == -p_parameter.m_max)
	{
		// For instance a bend, which looks best when it goes to both sides.
		setAround(p_motion, p_parameter, 0.0f, std::max(l_size, l_range / 16.0f));
		return;
	}
	float l_amount = std::max(0.3f * l_size, std::min(20.0f * p_parameter.m_speed, l_size));
	if (p_parameter.hasLimits() && l_range <= 300.0f * p_parameter.m_speed)
	{
		l_amount = 0.4f * l_range;
	}
	else if (l_size < p_parameter.m_speed)
	{
		l_amount = 50.0f * p_parameter.m_speed;
	}
	setGrowing(p_motion, p_parameter, p_value, l_amount);
}

// Far enough to see it well, but not out of the picture: 1, 2 or 5, or ten times as much and so on.
static float getReach()
{
	const float l_reach = 0.08f * std::max(Scene::getSingleton()->m_camera.m_distance, 0.01f);
	const float l_ten = std::pow(10.0f, std::floor(std::log10(l_reach))), l_part = l_reach / l_ten;
	return l_ten * (l_part < 1.4f ? 1.0f : l_part < 3.0f ? 2.0f : l_part < 7.0f ? 5.0f : 10.0f);
}

static void setPlaceEnds(Motion& p_motion, const Parameter& p_parameter, float p_value, Choice p_choice)
{
	switch (p_choice)
	{
	case Choice::BOUNCE:
	case Choice::MUSIC:
		p_motion.m_from = p_value;
		p_motion.m_to = roundToStep(p_value + 2.0f * getReach(), p_parameter);
		break;
	case Choice::FLOW:
		// As far as repeated copies are apart when they are new, so that endless ones go on forever.
		setAround(p_motion, p_parameter, p_value, 1.5f);
		break;
	case Choice::CIRCLE:
		setAround(p_motion, p_parameter, p_value, 2.0f * getReach());
		break;
	default:
		setAround(p_motion, p_parameter, p_value, getReach());
		break;
	}
}

static void setAngleEnds(Motion& p_motion, const Parameter& p_parameter, float p_value, Choice p_choice)
{
	if (p_choice == Choice::SPIN || p_choice == Choice::BOUNCE || p_choice == Choice::MUSIC)
	{
		p_motion.m_from = p_value;
		p_motion.m_to = p_value + (p_choice == Choice::SPIN ? 360.0f : 45.0f);
	}
	else
	{
		setAround(p_motion, p_parameter, p_value, 30.0f);
	}
}

// The closest color of the palette, and from there one that it blends well with. Some pairs would turn gray or brown on
// the way.
static unsigned int findPartner(const Parameter& p_color)
{
	static const int s_partners[Palette::COLUMNS] = { 2, 7, 7, 5, 6, 7, 4, 2 };
	int l_row = 0, l_column = 0;
	float l_closest = 10.0f;
	for (int i = 0; i < Palette::ROWS * Palette::COLUMNS; i++)
	{
		float l_distance = 0.0f;
		for (int l_channel = 0; l_channel < 3; l_channel++)
		{
			const float l_difference = p_color.m_numbers[l_channel].m_value - Palette::getChannel(Palette::COLORS[i / Palette::COLUMNS][i % Palette::COLUMNS], l_channel);
			l_distance += l_difference * l_difference;
		}
		if (l_distance < l_closest)
		{
			l_closest = l_distance;
			l_row = i / Palette::COLUMNS;
			l_column = i % Palette::COLUMNS;
		}
	}
	// The last row has grays and browns, which all go well with pink.
	return l_row == Palette::ROWS - 1 ? Palette::COLORS[0][7] : Palette::COLORS[l_row][s_partners[l_column]];
}

// STARTING AND STOPPING

// How often it can repeat without getting hectic.
static int getRepeats(const Parameter& p_parameter, Choice p_choice)
{
	if (p_choice == Choice::MUSIC)
	{
		return 1;
	}
	float l_seconds = 3.0f;
	if (p_choice == Choice::BOUNCE || p_choice == Choice::PULSE)
	{
		l_seconds = 1.5f;
	}
	else if (p_choice == Choice::DRIFT || p_choice == Choice::SPIN || p_parameter.m_type == Parameter::Type::COLOR)
	{
		l_seconds = 6.0f;
	}
	return std::min(std::max((int)std::lround(Timeline::getLength() / l_seconds), 1), 12);
}

void MotionMaker::start(Parameter& p_parameter, const Parameter* p_default, int p_index, Choice p_choice, bool p_isAxisChosen)
{
	if (p_parameter.m_numbers[p_index].isMoving())
	{
		stop(p_parameter, p_index);
	}
	const bool l_isPlace = isPlace(p_parameter, p_default);
	std::vector<int> l_group = { p_index };
	if (p_parameter.m_type == Parameter::Type::COLOR)
	{
		l_group = { 0, 1, 2 };
	}
	else if (p_choice == Choice::CIRCLE)
	{
		// Flat on the ground, or standing up for someone who chose y. What moves already keeps doing that if possible.
		const int l_best = p_index == 0 ? 2 : 0, l_other = 3 - p_index - l_best;
		l_group.push_back(p_parameter.m_numbers[l_best].isMoving() && !p_parameter.m_numbers[l_other].isMoving() ? l_other : l_best);
	}
	else if (p_choice == Choice::DRIFT && l_isPlace && !p_isAxisChosen && !p_parameter.isMoving())
	{
		l_group = { 0, 1, 2 };
	}

	const unsigned int l_partner = p_parameter.m_type == Parameter::Type::COLOR ? findPartner(p_parameter) : 0;
	for (int i = 0; i < (int)l_group.size(); i++)
	{
		Number& l_number = p_parameter.m_numbers[l_group[i]];
		Motion l_motion;
		l_motion.m_kind = getKind(p_choice);
		l_motion.m_repeats = getRepeats(p_parameter, p_choice);
		if (p_choice == Choice::RAINBOW)
		{
			l_motion.m_from = 0.2f;
			l_motion.m_to = 1.0f;
			l_motion.m_offset = i == 0 ? 0.0f : 1.0f - i * THIRD;
		}
		else if (p_parameter.m_type == Parameter::Type::COLOR)
		{
			l_motion.m_from = l_number.m_value;
			l_motion.m_to = Palette::getChannel(l_partner, i);
		}
		else if (p_parameter.m_type == Parameter::Type::ANGLE)
		{
			setAngleEnds(l_motion, p_parameter, l_number.m_value, p_choice);
		}
		else if (l_isPlace)
		{
			l_motion.m_offset = i * (p_choice == Choice::CIRCLE ? QUARTER : THIRD);
			setPlaceEnds(l_motion, p_parameter, l_number.m_value, p_choice);
		}
		else
		{
			setSizeEnds(l_motion, p_parameter, l_number.m_value);
		}
		l_number.m_motion = l_motion;
	}
}

void MotionMaker::stop(Parameter& p_parameter, int p_index)
{
	const bool l_isRainbow = getChoice(p_parameter, p_index) == Choice::RAINBOW, l_isColor = p_parameter.m_type == Parameter::Type::COLOR;
	const std::vector<int> l_group = getGroup(p_parameter, p_index);
	const auto l_isOutside = [&](int p_number) {
		const Number& l_number = p_parameter.m_numbers[p_number];
		return l_number.m_value < std::min(l_number.m_motion.m_from, l_number.m_motion.m_to) || l_number.m_value > std::max(l_number.m_motion.m_from, l_number.m_motion.m_to);
	};
	// Half of a color would be another color.
	const bool l_isOtherColor = l_isColor && !l_isRainbow && std::any_of(l_group.begin(), l_group.end(), l_isOutside);
	for (const int l_member : l_group)
	{
		Number& l_number = p_parameter.m_numbers[l_member];
		const Motion& l_motion = l_number.m_motion;
		if (l_isOtherColor)
		{
			l_number.m_value = l_motion.m_from;
		}
		else if (!l_isColor && l_isOutside(l_member))
		{
			l_number.m_value = std::fabs(l_number.m_value - l_motion.m_to) < std::fabs(l_number.m_value - l_motion.m_from) ? l_motion.m_to : l_motion.m_from;
		}
		l_number.m_motion = Motion();
	}
}

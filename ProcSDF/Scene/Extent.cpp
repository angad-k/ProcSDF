#include "Scene/Extent.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "Rendering/TextAtlas.h"
#include "Scene/Node.h"

static const float DEGREES = 0.0174532925f;

static float getValue(const Node* p_node, const std::string& p_key, int p_number = 0)
{
	for (const Parameter& l_parameter : p_node->m_parameters)
	{
		if (l_parameter.m_key == p_key)
		{
			return l_parameter.m_numbers.at(p_number).get();
		}
	}
	return 0.0f;
}

// Nothing can be drawn at size 0, and dividing by it would ruin the picture.
static float getScale(const Node* p_node)
{
	const float l_factor = getValue(p_node, "factor");
	return std::abs(l_factor) < 0.001f ? 0.001f : l_factor;
}

// How many copies Repeat puts in a row along an axis. An endless row does end, but too far away to see it.
static const float ENDLESS_COPIES = 2000001.0f;
static float getCopies(const Node* p_node, int p_axis)
{
	if (std::abs(getValue(p_node, "spacing", p_axis)) < 0.0001f)
	{
		return 1.0f;
	}
	return getValue(p_node, "endless") > 0.5f ? ENDLESS_COPIES : std::max(std::round(getValue(p_node, "copies")), 1.0f);
}

// Whether chance has a say in where the copies of Repeat are.
static bool isVaried(const Node* p_node)
{
	return getValue(p_node, "gaps") > 0.0f || getValue(p_node, "turn") != 0.0f
		|| getValue(p_node, "shuffle", 0) != 0.0f || getValue(p_node, "shuffle", 1) != 0.0f || getValue(p_node, "shuffle", 2) != 0.0f;
}

static bool isMirrored(const Node* p_node, int p_axis)
{
	const char* const l_keys[3] = { "x", "y", "z" };
	return getValue(p_node, l_keys[p_axis]) >= 0.5f;
}

// How exact the numbers of a box are at some place, compared to how big the box is.
static float getTolerance(const Extent& p_extent, int p_axis, float p_place)
{
	return 1e-5f * std::abs(p_extent.getReach(p_axis)) + 1e-6f * std::abs(p_place);
}

// The part of a circle that the middle line of Bend follows. It goes this far to both sides of the middle.
struct Arc
{
	double m_reach, m_turn, m_radius;
	bool m_isDown;

	explicit Arc(const Node* p_bend)
	{
		// It never gets completely straight, because then there would be no center to turn around.
		m_reach = 0.5 * std::max(std::abs(getValue(p_bend, "length")), 0.001f);
		m_turn = 0.5 * std::min(std::max(std::abs(getValue(p_bend, "angle")) * DEGREES, 0.0001f), 360.0f * DEGREES);
		m_radius = m_reach / m_turn;
		m_isDown = getValue(p_bend, "angle") < 0.0f;
	}
};

// Something endless stays where it is, however far it gets moved.
static void move(float& p_side, float p_by)
{
	if (std::abs(p_side) < Extent::ENDLESS)
	{
		p_side += p_by;
	}
}

static void grow(Extent& p_extent, float p_amount)
{
	const float l_amount = p_amount > 0.0f ? p_amount * p_extent.m_slack : p_amount;
	for (int i = 0; i < 3; i++)
	{
		move(p_extent.m_min[i], -l_amount);
		move(p_extent.m_max[i], l_amount);
	}
}

static Extent getShapeExtent(const Node* p_node)
{
	const std::string& l_type = p_node->m_type->m_name;
	Extent l_extent;
	const auto l_setReach = [&](float p_x, float p_y, float p_z, bool p_isEven = false) {
		const float l_reach[3] = { p_x, p_y, p_z };
		for (int i = 0; i < 3; i++)
		{
			l_extent.m_min[i] = -l_reach[i];
			l_extent.m_max[i] = l_reach[i];
			l_extent.m_isEven[i] = p_isEven;
		}
	};

	if (l_type == "Sphere")
	{
		const float l_radius = getValue(p_node, "radius");
		l_setReach(l_radius, l_radius, l_radius, true);
	}
	else if (l_type == "Box" || l_type == "RoundBox" || l_type == "BoxFrame")
	{
		l_setReach(0.5f * getValue(p_node, "size", 0), 0.5f * getValue(p_node, "size", 1), 0.5f * getValue(p_node, "size", 2), true);
	}
	else if (l_type == "Cylinder" || l_type == "Capsule")
	{
		const float l_radius = getValue(p_node, "radius");
		float l_squares[3], l_length = 0.0f;
		for (int i = 0; i < 3; i++)
		{
			const float l_side = getValue(p_node, "end", i) - getValue(p_node, "start", i);
			l_squares[i] = l_side * l_side;
			l_length += l_squares[i];
		}
		for (int i = 0; i < 3; i++)
		{
			// The flat ends of a cylinder stick out less, the more it points along an axis.
			const float l_out = l_type == "Capsule" || l_length < 1e-8f ? l_radius : l_radius * std::sqrt(std::max(1.0f - l_squares[i] / l_length, 0.0f));
			l_extent.m_min[i] = std::min(getValue(p_node, "start", i), getValue(p_node, "end", i)) - l_out;
			l_extent.m_max[i] = std::max(getValue(p_node, "start", i), getValue(p_node, "end", i)) + l_out;
			// Only the ones that are slanted against the axis have different halves.
			l_extent.m_isEven[i] = l_squares[i] == 0.0f || l_squares[i] == l_length;
		}
	}
	else if (l_type == "Cone")
	{
		const float l_radius = std::max(getValue(p_node, "radius"), 0.001f);
		l_setReach(l_radius, 0.0f, l_radius, true);
		l_extent.m_min[1] = -std::max(getValue(p_node, "height"), 0.001f);
		l_extent.m_isEven[1] = false;
	}
	else if (l_type == "Torus")
	{
		const float l_tube = getValue(p_node, "tube");
		const float l_radius = getValue(p_node, "radius") + l_tube;
		l_setReach(l_radius, l_tube, l_radius, true);
	}
	else if (l_type == "Text")
	{
		const float l_size = std::max(getValue(p_node, "size"), 0.001f);
		const ImVec2 l_reach = TextAtlas::getReach(p_node->m_text);
		l_setReach(l_reach.x * l_size, l_reach.y * l_size, 0.5f * getValue(p_node, "depth"));
	}
	return l_extent;
}

static Extent getOperationExtent(const Node* p_node, const std::vector<Extent>& p_inputs)
{
	const std::string& l_type = p_node->m_type->m_name;
	Extent l_extent = p_inputs[0];
	for (int i = 0; i < 3 && p_inputs.size() > 1; i++)
	{
		const float l_middle = p_inputs[0].getMiddle(i);
		l_extent.m_isEven[i] = p_inputs[0].m_isEven[i] && p_inputs[1].m_isEven[i]
			&& std::abs(l_middle - p_inputs[1].getMiddle(i)) <= getTolerance(p_inputs[0], i, l_middle);
	}
	if (l_type == "Union")
	{
		for (int i = 0; i < 3; i++)
		{
			l_extent.m_min[i] = std::min(l_extent.m_min[i], p_inputs[1].m_min[i]);
			l_extent.m_max[i] = std::max(l_extent.m_max[i], p_inputs[1].m_max[i]);
		}
		l_extent.m_slack = std::max(l_extent.m_slack, p_inputs[1].m_slack);
		// This is how much get_melting adds at most.
		grow(l_extent, 0.25f * std::max(getValue(p_node, "blend"), 0.0f));
	}
	else if (l_type == "Intersection")
	{
		for (int i = 0; i < 3; i++)
		{
			l_extent.m_min[i] = std::max(l_extent.m_min[i], p_inputs[1].m_min[i]);
			l_extent.m_max[i] = std::min(l_extent.m_max[i], p_inputs[1].m_max[i]);
		}
		// The distance to an edge between the two is only the one to the closest side.
		l_extent.m_slack = 1.4142136f * std::max(l_extent.m_slack, p_inputs[1].m_slack);
	}
	else if (l_type == "Round")
	{
		grow(l_extent, getValue(p_node, "radius"));
	}
	else if (l_type == "Onion")
	{
		grow(l_extent, 0.5f * getValue(p_node, "thickness"));
	}
	else if (l_type != "Subtraction")
	{
		return Extent();
	}
	return l_extent;
}

// Turns the box from one axis towards another.
static Extent rotate(const Extent& p_extent, int p_from, int p_to, float p_degrees)
{
	const float l_cosine = std::cos(p_degrees * DEGREES), l_sine = std::sin(p_degrees * DEGREES);
	const float l_factors[2][2] = { { l_cosine, -l_sine }, { l_sine, l_cosine } };
	const int l_axes[2] = { p_from, p_to };
	Extent l_extent = p_extent;
	// The two axes change places with every quarter of a turn, and in between nothing is even anymore.
	const bool l_isHalfTurn = std::abs(l_sine) < 1e-6f, l_isQuarterTurn = std::abs(l_cosine) < 1e-6f;
	l_extent.m_isEven[p_from] = (l_isHalfTurn && p_extent.m_isEven[p_from]) || (l_isQuarterTurn && p_extent.m_isEven[p_to]);
	l_extent.m_isEven[p_to] = (l_isHalfTurn && p_extent.m_isEven[p_to]) || (l_isQuarterTurn && p_extent.m_isEven[p_from]);
	for (int i = 0; i < 2; i++)
	{
		float l_min = 0.0f, l_max = 0.0f, l_endless = 0.0f;
		for (int j = 0; j < 2; j++)
		{
			const float l_factor = l_factors[i][j];
			const float l_a = p_extent.m_min[l_axes[j]], l_b = p_extent.m_max[l_axes[j]];
			// At a right angle one of them doesn't count, which has to work for endless ones as well.
			if (std::abs(l_factor) < 1e-6f)
			{
				continue;
			}
			if (p_extent.isEndless(l_axes[j]))
			{
				l_endless = std::max({ l_endless, std::abs(l_a), std::abs(l_b) });
			}
			l_min += std::min(l_a * l_factor, l_b * l_factor);
			l_max += std::max(l_a * l_factor, l_b * l_factor);
		}
		l_extent.m_min[l_axes[i]] = l_endless > 0.0f ? -l_endless : l_min;
		l_extent.m_max[l_axes[i]] = l_endless > 0.0f ? l_endless : l_max;
	}
	return l_extent;
}

// The same as Bend in transforms.fs, but the other way around: from where something is to where it goes.
static Extent bend(const Extent& p_extent, const Arc& p_arc)
{
	Extent l_extent = p_extent;
	// Its distance is a lot shorter than the real one where things get squeezed together.
	l_extent.m_slack = 4.0f;
	l_extent.m_isEven[0] = p_extent.m_isEven[0] && std::abs(p_extent.getMiddle(0)) <= getTolerance(p_extent, 0, 0.0f);
	l_extent.m_isEven[1] = false;
	if (p_extent.isEndless(0) || p_extent.isEndless(1))
	{
		const float l_reach = std::max({ std::abs(p_extent.m_min[0]), std::abs(p_extent.m_max[0]), std::abs(p_extent.m_min[1]), std::abs(p_extent.m_max[1]) });
		l_extent.m_min[0] = l_extent.m_min[1] = -l_reach;
		l_extent.m_max[0] = l_extent.m_max[1] = l_reach;
		return l_extent;
	}

	const double l_radius = p_arc.m_radius;
	const double l_bottom = std::min((double)(p_arc.m_isDown ? -p_extent.m_max[1] : p_extent.m_min[1]), l_radius);
	const double l_top = std::min((double)(p_arc.m_isDown ? -p_extent.m_min[1] : p_extent.m_max[1]), l_radius);

	const double l_most = std::numeric_limits<double>::infinity();
	double l_min[2] = { l_most, l_most }, l_max[2] = { -l_most, -l_most };
	const auto l_include = [&](double p_x, double p_y) {
		l_min[0] = std::min(l_min[0], p_x);
		l_min[1] = std::min(l_min[1], p_y);
		l_max[0] = std::max(l_max[0], p_x);
		l_max[1] = std::max(l_max[1], p_y);
	};
	const double l_from = std::max((double)p_extent.m_min[0], -p_arc.m_reach), l_to = std::min((double)p_extent.m_max[0], p_arc.m_reach);
	if (l_from <= l_to)
	{
		// This part becomes a piece of a ring, which can stick out in between its corners as well.
		std::vector<double> l_angles = { l_from / l_radius, l_to / l_radius };
		for (int i = -2; i <= 2; i++)
		{
			const double l_angle = 1.5707963267949 * i;
			if (l_angle > l_angles[0] && l_angle < l_angles[1])
			{
				l_angles.push_back(l_angle);
			}
		}
		for (double l_angle : l_angles)
		{
			for (double l_height : { l_bottom, l_top })
			{
				l_include((l_radius - l_height) * std::sin(l_angle), l_radius - (l_radius - l_height) * std::cos(l_angle));
			}
		}
	}
	for (double l_side : { -1.0, 1.0 })
	{
		const double l_start = std::max(l_side < 0.0 ? -(double)p_extent.m_max[0] : (double)p_extent.m_min[0], p_arc.m_reach) - p_arc.m_reach;
		const double l_end = (l_side < 0.0 ? -(double)p_extent.m_min[0] : (double)p_extent.m_max[0]) - p_arc.m_reach;
		if (l_start > l_end)
		{
			continue;
		}
		for (double l_along : { l_start, l_end })
		{
			for (double l_height : { l_bottom, l_top })
			{
				l_include(l_side * ((l_radius - l_height) * std::sin(p_arc.m_turn) + l_along * std::cos(p_arc.m_turn)),
					l_radius - (l_radius - l_height) * std::cos(p_arc.m_turn) + l_along * std::sin(p_arc.m_turn));
			}
		}
	}

	l_extent.m_min[0] = (float)l_min[0];
	l_extent.m_max[0] = (float)l_max[0];
	l_extent.m_min[1] = (float)(p_arc.m_isDown ? -l_max[1] : l_min[1]);
	l_extent.m_max[1] = (float)(p_arc.m_isDown ? -l_min[1] : l_max[1]);
	return l_extent;
}

// The box that every copy of Repeat stays in, wherever chance puts it.
static Extent getCopyExtent(const Node* p_node, const Extent& p_input)
{
	Extent l_extent = p_input;
	if (getValue(p_node, "turn") != 0.0f)
	{
		const float l_reach = p_input.isEndless(0) || p_input.isEndless(2) ? Extent::UNKNOWN : std::hypot(p_input.getReach(0), p_input.getReach(2));
		for (int i : { 0, 2 })
		{
			l_extent.m_min[i] = p_input.getMiddle(i) - l_reach;
			l_extent.m_max[i] = p_input.getMiddle(i) + l_reach;
			l_extent.m_isEven[i] = false;
		}
	}
	for (int i = 0; i < 3; i++)
	{
		const float l_shuffle = std::abs(getValue(p_node, "shuffle", i));
		move(l_extent.m_min[i], -l_shuffle);
		move(l_extent.m_max[i], l_shuffle);
		l_extent.m_isEven[i] &= l_shuffle == 0.0f;
	}
	return l_extent;
}

static Extent getTransformExtent(const Node* p_node, const Extent& p_input)
{
	const std::string& l_type = p_node->m_type->m_name;
	Extent l_extent = p_input;
	if (l_type == "Translation")
	{
		for (int i = 0; i < 3; i++)
		{
			move(l_extent.m_min[i], getValue(p_node, "offset", i));
			move(l_extent.m_max[i], getValue(p_node, "offset", i));
		}
	}
	else if (l_type == "Rotation_X")
	{
		l_extent = rotate(p_input, 1, 2, getValue(p_node, "angle"));
	}
	else if (l_type == "Rotation_Y")
	{
		l_extent = rotate(p_input, 2, 0, getValue(p_node, "angle"));
	}
	else if (l_type == "Rotation_Z")
	{
		l_extent = rotate(p_input, 0, 1, getValue(p_node, "angle"));
	}
	else if (l_type == "Scale")
	{
		for (int i = 0; i < 3; i++)
		{
			if (!p_input.isEndless(i))
			{
				l_extent.m_min[i] *= getScale(p_node);
				l_extent.m_max[i] *= getScale(p_node);
			}
		}
	}
	else if (l_type == "Twist")
	{
		const float l_x = std::max(std::abs(p_input.m_min[0]), std::abs(p_input.m_max[0]));
		const float l_z = std::max(std::abs(p_input.m_min[2]), std::abs(p_input.m_max[2]));
		l_extent.m_max[0] = l_extent.m_max[2] = std::sqrt(l_x * l_x + l_z * l_z);
		l_extent.m_min[0] = l_extent.m_min[2] = -l_extent.m_max[0];
		l_extent.m_slack = 1.0f;
		std::fill(std::begin(l_extent.m_isEven), std::end(l_extent.m_isEven), false);
	}
	else if (l_type == "Bend")
	{
		l_extent = bend(p_input, Arc(p_node));
	}
	else if (l_type == "Repeat")
	{
		l_extent = getCopyExtent(p_node, p_input);
		for (int i = 0; i < 3; i++)
		{
			// Without some of the copies, the two halves aren't alike.
			l_extent.m_isEven[i] &= !isVaried(p_node);
			const float l_copies = getCopies(p_node, i);
			const float l_last = l_copies < ENDLESS_COPIES ? 0.5f * (l_copies - 1.0f) * std::abs(getValue(p_node, "spacing", i)) : 2.0f * Extent::ENDLESS;
			move(l_extent.m_min[i], -l_last);
			move(l_extent.m_max[i], l_last);
		}
	}
	else if (l_type == "Mirror")
	{
		for (int i = 0; i < 3; i++)
		{
			if (isMirrored(p_node, i))
			{
				move(l_extent.m_min[i], getValue(p_node, "distance"));
				move(l_extent.m_max[i], getValue(p_node, "distance"));
				l_extent.m_max[i] = std::max(std::abs(l_extent.m_min[i]), std::abs(l_extent.m_max[i]));
				l_extent.m_min[i] = -l_extent.m_max[i];
				l_extent.m_isEven[i] = true;
			}
		}
	}
	else
	{
		return Extent();
	}
	return l_extent;
}

// The same decisions as ShaderGenerator::generateNodeFunction makes. Empty when nothing comes out of the node.
static std::optional<Extent> combine(const Node* p_node, const std::vector<Extent>& p_inputs)
{
	Extent l_extent;
	if (p_inputs.size() < p_node->m_inputs.size() || p_node->is(NodeKind::OBJECT))
	{
		return p_inputs.empty() ? std::nullopt : std::optional<Extent>(p_inputs[0]);
	}
	if (!p_node->m_type->m_isCustom)
	{
		l_extent = p_node->is(NodeKind::SHAPE) ? getShapeExtent(p_node)
			: p_node->is(NodeKind::OPERATION) ? getOperationExtent(p_node, p_inputs)
			: getTransformExtent(p_node, p_inputs[0]);
	}
	for (int i = 0; i < 3; i++)
	{
		// The sides change places when a shape is scaled by less than 0, or when it vanishes. Something that comes after
		// it can bring it back then.
		if (l_extent.m_min[i] > l_extent.m_max[i])
		{
			std::swap(l_extent.m_min[i], l_extent.m_max[i]);
		}
		// Whatever isn't a number doesn't pass these either.
		if (!(l_extent.m_min[i] > -Extent::UNKNOWN))
		{
			l_extent.m_min[i] = -Extent::UNKNOWN;
		}
		if (!(l_extent.m_max[i] < Extent::UNKNOWN))
		{
			l_extent.m_max[i] = Extent::UNKNOWN;
		}
		// Nobody knows the middle of these.
		l_extent.m_isEven[i] &= !l_extent.isEndless(i);
	}
	return l_extent;
}

// REMEMBERING BOXES

static std::map<const Node*, std::optional<Extent>>* s_known = nullptr;

ExtentMemory::ExtentMemory() : m_last(s_known)
{
	s_known = &m_known;
}

ExtentMemory::~ExtentMemory()
{
	s_known = m_last;
}

Extent getExtent(const Node* p_node)
{
	if (!s_known)
	{
		// Many wires can come from the same node, so this is also useful for a single box.
		const ExtentMemory l_memory;
		return getExtent(p_node);
	}
	std::vector<const Node*> l_waiting;
	if (p_node && !s_known->count(p_node))
	{
		l_waiting.push_back(p_node);
	}
	while (!l_waiting.empty())
	{
		const Node* l_node = l_waiting.back();
		std::vector<Extent> l_inputs;
		bool l_isReady = true;
		for (const Node* l_input : l_node->m_inputs)
		{
			const auto l_entry = s_known->find(l_input);
			if (l_input && l_entry == s_known->end())
			{
				l_waiting.push_back(l_input);
				l_isReady = false;
			}
			else if (l_input && l_entry->second)
			{
				l_inputs.push_back(*l_entry->second);
			}
		}
		if (l_isReady)
		{
			(*s_known)[l_node] = combine(l_node, l_inputs);
			l_waiting.pop_back();
		}
	}
	return p_node ? (*s_known)[p_node].value_or(Extent()) : Extent();
}

// WHAT THE SHADER GETS

// Even the most crowded copies can't keep the graphics card busy with more places than this.
static const int PLACES_LIMIT = 64;

Effort getEffort(const Node* p_node)
{
	Effort l_effort = { 1, 1, 1, 0 };
	const std::string& l_type = p_node->m_type->m_name;
	if (l_type == "Union" || l_type == "Subtraction" || l_type == "Intersection")
	{
		l_effort[0] = getValue(p_node, "blend") > 0.0f ? 1 : 0;
	}
	if (!p_node->m_type->m_hasPlaces)
	{
		return l_effort;
	}

	const bool l_isVaried = l_type == "Repeat" && isVaried(p_node);
	l_effort[3] = l_isVaried ? 1 : 0;
	const Extent l_box = l_isVaried ? getCopyExtent(p_node, getExtent(p_node->m_inputs[0])) : getExtent(p_node->m_inputs[0]);
	for (int i = 0; i < 3; i++)
	{
		const float l_middle = l_box.getMiddle(i), l_reach = l_box.getReach(i), l_tolerance = getTolerance(l_box, i, l_middle);
		if (l_type == "Repeat" && getCopies(p_node, i) > 1.0f)
		{
			// Between two copies the closest one counts if both halves of the shape are the same and it doesn't reach over
			// to its neighbors. Otherwise a part of the next one can be closer, and so on for every spacing that it is wider.
			// If nobody knows how big the shape is, every copy gets the room up to its neighbors.
			const float l_width = l_box.isEndless(i) ? 1.0f : 2.0f * (l_reach - l_tolerance) / std::abs(getValue(p_node, "spacing", i));
			// When some are missing, the shader has to know that nothing else is close by. The quarter makes sure that this is
			// never too short a way, because every ray has to go through there.
			const float l_neighbors = l_isVaried ? std::ceil(l_width + 0.25f) - 1.0f : l_box.m_isEven[i] && l_width <= 1.0f ? 0.0f : std::ceil(l_width);
			l_effort[i] = (int)std::min({ 1.0f + std::max(l_neighbors, 0.0f), getCopies(p_node, i), (float)PLACES_LIMIT });
		}
		else if (l_type == "Mirror" && isMirrored(p_node, i))
		{
			// The mirror image can only be closer if the shape goes through the mirror.
			l_effort[i] = std::abs(l_middle + getValue(p_node, "distance")) < l_reach - l_tolerance ? 2 : 1;
		}
		else if (l_type == "Bend" && i == 0)
		{
			// The same with its two halves. They stay on their sides unless the ends come over to the other one.
			Extent l_half = l_box;
			l_half.m_min[0] = 0.0f;
			const bool l_isEven = l_box.m_isEven[0] && std::abs(l_middle) <= l_tolerance;
			l_effort[i] = l_isEven && bend(l_half, Arc(p_node)).m_min[0] >= -l_tolerance ? 1 : 2;
		}
	}
	while (l_effort[0] * l_effort[1] * l_effort[2] > PLACES_LIMIT)
	{
		(*std::max_element(l_effort.begin(), l_effort.begin() + 3))--;
	}
	return l_effort;
}

std::vector<Uniform> getTransformUniforms(const Node* p_node)
{
	const std::string& l_type = p_node->m_type->m_name;
	std::vector<Uniform> l_uniforms;
	const auto l_add = [&](const std::string& p_key, auto... p_values) {
		l_uniforms.emplace_back("u_" + p_node->getVariableName() + "_" + p_key, (float)p_values...);
	};
	if (l_type == "Scale")
	{
		l_add("factor", 1.0f / getScale(p_node), std::abs(getScale(p_node)));
		return l_uniforms;
	}

	const Extent l_box = getExtent(p_node->m_inputs[0]);
	if (l_type == "Twist")
	{
		l_add("turn", getValue(p_node, "angle") * DEGREES);
		l_add("room", getExtent(p_node).m_max[0], l_box.getMiddle(1), l_box.getReach(1));
	}
	else if (l_type == "Bend")
	{
		const Arc l_arc(p_node);
		const double l_sine = std::sin(l_arc.m_turn), l_cosine = std::cos(l_arc.m_turn);
		l_add("center", l_box.getMiddle(0), l_box.getMiddle(1), l_box.getMiddle(2));
		l_add("reach", l_box.getReach(0), l_box.getReach(1), l_box.getReach(2));
		l_add("arc", 1.0 / l_arc.m_radius, l_arc.m_reach, l_arc.m_isDown ? -1.0 : 1.0);
		l_add("arm", l_cosine, l_sine);
		l_add("arm_offset", l_arc.m_reach - l_arc.m_radius * l_sine, l_arc.m_radius * (1.0 - l_cosine));
	}
	else if (l_type == "Repeat")
	{
		float l_spacing[3], l_last[3];
		for (int i = 0; i < 3; i++)
		{
			const float l_copies = getCopies(p_node, i);
			l_spacing[i] = l_copies > 1.0f ? std::abs(getValue(p_node, "spacing", i)) : 1.0f;
			l_last[i] = 0.5f * (l_copies - 1.0f);
		}
		l_add("center", l_box.getMiddle(0), l_box.getMiddle(1), l_box.getMiddle(2));
		l_add("spacing", l_spacing[0], l_spacing[1], l_spacing[2]);
		l_add("last", l_last[0], l_last[1], l_last[2]);
		// The rest is only for RepeatVaried. See ShaderGenerator::generateCall.
		const Extent l_copy = getCopyExtent(p_node, l_box);
		float l_room[3];
		for (int i = 0; i < 3; i++)
		{
			l_room[i] = l_copy.isEndless(i) ? 0.5f * l_spacing[i] : l_copy.getReach(i);
		}
		l_add("room", l_room[0], l_room[1], l_room[2]);
		l_add("shuffle", getValue(p_node, "shuffle", 0), getValue(p_node, "shuffle", 1), getValue(p_node, "shuffle", 2));
		l_add("chance", getValue(p_node, "gaps"), getValue(p_node, "turn") * DEGREES, getValue(p_node, "seed"));
	}
	else if (l_type == "Mirror")
	{
		float l_side[3], l_offset[3];
		for (int i = 0; i < 3; i++)
		{
			l_offset[i] = isMirrored(p_node, i) ? getValue(p_node, "distance") : 0.0f;
			l_side[i] = !isMirrored(p_node, i) ? 0.0f : l_box.getMiddle(i) + l_offset[i] < 0.0f ? -1.0f : 1.0f;
		}
		l_add("side", l_side[0], l_side[1], l_side[2]);
		l_add("offset", l_offset[0], l_offset[1], l_offset[2]);
	}
	return l_uniforms;
}

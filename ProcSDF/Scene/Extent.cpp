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

static bool isMirrored(const Node* p_node, int p_axis)
{
	const char* const l_keys[3] = { "x", "y", "z" };
	return getValue(p_node, l_keys[p_axis]) >= 0.5f;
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
	const auto l_setReach = [&](float p_x, float p_y, float p_z) {
		const float l_reach[3] = { p_x, p_y, p_z };
		for (int i = 0; i < 3; i++)
		{
			l_extent.m_min[i] = -l_reach[i];
			l_extent.m_max[i] = l_reach[i];
		}
	};

	if (l_type == "Sphere")
	{
		const float l_radius = getValue(p_node, "radius");
		l_setReach(l_radius, l_radius, l_radius);
	}
	else if (l_type == "Box" || l_type == "RoundBox" || l_type == "BoxFrame")
	{
		l_setReach(0.5f * getValue(p_node, "size", 0), 0.5f * getValue(p_node, "size", 1), 0.5f * getValue(p_node, "size", 2));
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
		}
	}
	else if (l_type == "Cone")
	{
		const float l_radius = std::max(getValue(p_node, "radius"), 0.001f);
		l_setReach(l_radius, 0.0f, l_radius);
		l_extent.m_min[1] = -std::max(getValue(p_node, "height"), 0.001f);
	}
	else if (l_type == "Torus")
	{
		const float l_tube = getValue(p_node, "tube");
		const float l_radius = getValue(p_node, "radius") + l_tube;
		l_setReach(l_radius, l_tube, l_radius);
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
	}
	else if (l_type == "Bend")
	{
		l_extent = bend(p_input, Arc(p_node));
	}
	else if (l_type == "Repeat")
	{
		for (int i = 0; i < 3; i++)
		{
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
	}
	return l_extent;
}

Extent getExtent(const Node* p_node)
{
	if (!p_node)
	{
		return Extent();
	}
	// Many wires can come from the same node, so this remembers the ones that are done.
	std::map<const Node*, std::optional<Extent>> l_known;
	std::vector<const Node*> l_waiting = { p_node };
	while (!l_waiting.empty())
	{
		const Node* l_node = l_waiting.back();
		std::vector<Extent> l_inputs;
		bool l_isReady = true;
		for (const Node* l_input : l_node->m_inputs)
		{
			const auto l_entry = l_known.find(l_input);
			if (l_input && l_entry == l_known.end())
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
			l_known[l_node] = combine(l_node, l_inputs);
			l_waiting.pop_back();
		}
	}
	return l_known[p_node].value_or(Extent());
}

std::vector<Uniform> getLookupUniforms(const Node* p_node)
{
	const std::string& l_type = p_node->m_type->m_name;
	std::vector<Uniform> l_uniforms;
	const auto l_add = [&](const std::string& p_key, auto... p_values) {
		l_uniforms.emplace_back("u_" + p_node->getVariableName() + "_" + p_key, (float)p_values...);
	};
	if (l_type == "Scale")
	{
		l_add("factor", getScale(p_node));
		return l_uniforms;
	}

	const Extent l_box = getExtent(p_node->m_inputs[0]);
	float l_center[3], l_reach[3], l_places[3], l_distance[3];
	for (int i = 0; i < 3; i++)
	{
		l_center[i] = 0.5f * (l_box.m_min[i] + l_box.m_max[i]);
		l_reach[i] = 0.5f * (l_box.m_max[i] - l_box.m_min[i]);
		l_places[i] = 1.0f;
		l_distance[i] = 0.0f;
	}
	if (l_type == "Twist")
	{
		l_add("turn", getValue(p_node, "angle") * DEGREES);
		l_add("room", getExtent(p_node).m_max[0], l_center[1], l_reach[1]);
		return l_uniforms;
	}

	if (l_type == "Bend")
	{
		// Its two halves.
		l_places[0] = 2.0f;
	}
	for (int i = 0; i < 3; i++)
	{
		if (l_type == "Repeat")
		{
			l_places[i] = getCopies(p_node, i);
			l_distance[i] = l_places[i] > 1.0f ? std::abs(getValue(p_node, "spacing", i)) : 1.0f;
			// If nobody knows how big the shape is, every copy gets the room up to its neighbors.
			if (l_places[i] > 1.0f && l_reach[i] > 0.5f * Extent::UNKNOWN)
			{
				l_reach[i] = 0.5f * l_distance[i];
			}
		}
		else if (l_type == "Mirror" && isMirrored(p_node, i))
		{
			l_places[i] = 2.0f;
			l_distance[i] = getValue(p_node, "distance");
		}
	}
	l_add("places", l_places[0], l_places[1], l_places[2]);
	l_add("center", l_center[0], l_center[1], l_center[2]);
	l_add("reach", l_reach[0], l_reach[1], l_reach[2]);
	if (l_type == "Bend")
	{
		const Arc l_arc(p_node);
		const double l_sine = std::sin(l_arc.m_turn), l_cosine = std::cos(l_arc.m_turn);
		l_add("arc", 1.0 / l_arc.m_radius, l_arc.m_reach, l_arc.m_isDown ? -1.0 : 1.0);
		l_add("arm", l_cosine, l_sine);
		l_add("arm_offset", l_arc.m_reach - l_arc.m_radius * l_sine, l_arc.m_radius * (1.0 - l_cosine));
	}
	else
	{
		l_add(l_type == "Repeat" ? "spacing" : "offset", l_distance[0], l_distance[1], l_distance[2]);
	}
	return l_uniforms;
}

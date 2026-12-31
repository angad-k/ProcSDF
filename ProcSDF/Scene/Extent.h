#pragma once
#include <array>
#include <map>
#include <optional>
#include <vector>
#include "Common/parameter.h"
struct Node;

// A box along the axes that all of a shape fits into. It can be bigger than it has to be.
struct Extent
{
	// How far something reaches that goes on forever, and something that nobody knows the size of, like custom shapes.
	static constexpr float ENDLESS = 1e9f;
	static constexpr float UNKNOWN = 1e10f;

	// The corners. The minimum is above the maximum when nothing is left of the shape.
	float m_min[3] = { -UNKNOWN, -UNKNOWN, -UNKNOWN };
	float m_max[3] = { UNKNOWN, UNKNOWN, UNKNOWN };
	// How many times further away than its distance says the box can be. This is how much further than the amount an
	// inflated shape can reach.
	float m_slack = 1.0f;
	// Whether the two halves of the shape are mirror images of each other, for every axis.
	bool m_isEven[3] = { false, false, false };

	bool isEndless(int p_axis) const
	{
		return m_max[p_axis] >= ENDLESS || m_min[p_axis] <= -ENDLESS;
	}
	float getMiddle(int p_axis) const
	{
		return 0.5f * (m_min[p_axis] + m_max[p_axis]);
	}
	// How far it goes from the middle to both sides.
	float getReach(int p_axis) const
	{
		return 0.5f * (m_max[p_axis] - m_min[p_axis]);
	}
};

// The box of what comes out of a node right now. For an object it is the box of its shape.
Extent getExtent(const Node* p_node);

// While one of these exists, no box is worked out twice. That is for when many of them are needed at once, and nothing
// may change meanwhile.
class ExtentMemory
{
	std::map<const Node*, std::optional<Extent>>* const m_last;
	std::map<const Node*, std::optional<Extent>> m_known;
public:
	ExtentMemory();
	~ExtentMemory();
	ExtentMemory(const ExtentMemory&) = delete;
	ExtentMemory& operator=(const ExtentMemory&) = delete;
};

// How much the shader has to do for a node right now. For a transform that is in how many places it has to look for its
// shape along every axis. That is 1 when the closest copy of the shape is always the one that counts. For an operation the
// first number is 1 if its shapes melt into each other, and 0 if not.
// The last number is 1 when the copies of a Repeat aren't all the same.
// Shaders that can do no more than what is needed compile and draw a lot faster.
typedef std::array<int, 4> Effort;
Effort getEffort(const Node* p_node);

// What a transform with m_changesDistance or m_hasPlaces tells the shader instead of its parameters, in the order that its
// function in transforms.fs gets them.
std::vector<Uniform> getTransformUniforms(const Node* p_node);

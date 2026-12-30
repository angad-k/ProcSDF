#pragma once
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

	bool isEndless(int p_axis) const
	{
		return m_max[p_axis] >= ENDLESS || m_min[p_axis] <= -ENDLESS;
	}
};

// The box of what comes out of a node right now. For an object it is the box of its shape.
Extent getExtent(const Node* p_node);

// What a transform with m_lookups tells the shader instead of its parameters, in the order that its function in
// transforms.fs gets them. It is faster to work these out here than for every distance.
std::vector<Uniform> getLookupUniforms(const Node* p_node);

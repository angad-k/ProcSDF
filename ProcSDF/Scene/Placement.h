#pragma once
#include <vector>
#include "Common/Vec3.h"
#include "Scene/Node.h"

// How something is put into the space around it: it gets another size, is turned and then moved.
struct Pose
{
	// Where its axes point to.
	Vec3 m_axes[3] = { Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f) };
	float m_scale = 1.0f;
	Vec3 m_offset;

	// What becomes of a direction, without the size.
	Vec3 turn(const Vec3& p_direction) const;
	Vec3 turnBack(const Vec3& p_direction) const;
	// What becomes of a position.
	Vec3 place(const Vec3& p_position) const;
	// This one, and after that the other one.
	Pose then(const Pose& p_next) const;
};

// Moves, turns and resizes a part of the scene. It changes the transforms that are on the wire behind that part already,
// and adds the ones that are missing.
class Placement
{
private:
	// The part is what goes into this input: it comes from the source and passes the transforms on its way.
	Node* m_end = nullptr;
	int m_input = 0;
	std::vector<Node*> m_transforms;

	// The last transform of a type that only transforms come after which don't bend anything. -1 when there is none.
	int findLast(const std::string& p_type) const;
	// Puts a new one at the end, or in front of the one that moves everything to its place. Returns where it is now.
	int insert(const std::string& p_type);
	// What happens to the part after one of its transforms, up to the world.
	Pose getPoseAfter(int p_transform) const;
	// Moves the part so that its middle gets to a position. Only counts with what comes after a transform.
	void moveMiddle(const Vec3& p_middle, int p_after);
public:
	// The part that a node belongs to: an object stands for all that goes into it, other nodes for what they put on their
	// wire. It is only valid for as long as nobody changes the wires.
	explicit Placement(Node* p_node);
	// Whether the node is wired to something.
	bool isValid() const
	{
		return m_end != nullptr;
	}
	const std::vector<Node*>& getTransforms() const
	{
		return m_transforms;
	}

	// Roughly its middle in the world, at this moment.
	Vec3 getMiddle() const;
	// The direction in the world that it turns around with turn(0) for x, turn(1) for y and turn(2) for z.
	Vec3 getAxis(int p_axis) const;

	void move(const Vec3& p_by);
	// These two leave the middle where it is.
	void turn(int p_axis, float p_degrees);
	void resize(float p_factor);
};
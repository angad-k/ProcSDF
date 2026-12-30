#include "Scene/Placement.h"
#include <algorithm>
#include <map>
#include "Scene/Scene.h"

static const std::string MOVE = "Translation";
static const std::string RESIZE = "Scale";
static const std::string TURN[3] = { "Rotation_X", "Rotation_Y", "Rotation_Z" };

// POSES

Vec3 Pose::turn(const Vec3& p_direction) const
{
	return m_axes[0] * p_direction.x + m_axes[1] * p_direction.y + m_axes[2] * p_direction.z;
}

Vec3 Pose::turnBack(const Vec3& p_direction) const
{
	return Vec3(dot(m_axes[0], p_direction), dot(m_axes[1], p_direction), dot(m_axes[2], p_direction));
}

Vec3 Pose::place(const Vec3& p_position) const
{
	return turn(p_position) * m_scale + m_offset;
}

Pose Pose::then(const Pose& p_next) const
{
	Pose l_pose;
	for (int i = 0; i < 3; i++)
	{
		l_pose.m_axes[i] = p_next.turn(m_axes[i]);
	}
	l_pose.m_scale = m_scale * p_next.m_scale;
	l_pose.m_offset = p_next.place(m_offset);
	return l_pose;
}

static float getNumber(const Node* p_node, const std::string& p_key, int p_index = 0)
{
	const Parameter* l_parameter = findParameter(const_cast<Node*>(p_node)->m_parameters, p_key);
	return l_parameter ? l_parameter->m_numbers[p_index].get() : 0.0f;
}

static Vec3 getVector(const Node* p_node, const std::string& p_key)
{
	return Vec3(getNumber(p_node, p_key, 0), getNumber(p_node, p_key, 1), getNumber(p_node, p_key, 2));
}

// Whether a transform is one of those that have a pose. The others bend or repeat things, which leaves them about there.
static bool hasPose(const Node* p_transform)
{
	const std::string& l_name = p_transform->m_type->m_name;
	return !p_transform->m_type->m_isCustom && (l_name == MOVE || l_name == RESIZE || std::find(TURN, TURN + 3, l_name) != TURN + 3);
}

static Pose getPose(const Node* p_transform)
{
	Pose l_pose;
	if (!hasPose(p_transform))
	{
		return l_pose;
	}
	const std::string& l_name = p_transform->m_type->m_name;
	if (l_name == MOVE)
	{
		l_pose.m_offset = getVector(p_transform, "offset");
	}
	else if (l_name == RESIZE)
	{
		// Like in transforms.fs, where nothing can have the size 0.
		const float l_factor = getNumber(p_transform, "factor");
		l_pose.m_scale = std::fabs(l_factor) < 0.001f ? 0.001f : l_factor;
	}
	else
	{
		const int l_axis = (int)(std::find(TURN, TURN + 3, l_name) - TURN);
		const float l_angle = getNumber(p_transform, "angle") * 3.14159265f / 180.0f;
		// The other two axes in the order in which it turns one towards the other.
		const Vec3 l_first = l_pose.m_axes[(l_axis + 1) % 3], l_second = l_pose.m_axes[(l_axis + 2) % 3];
		l_pose.m_axes[(l_axis + 1) % 3] = l_first * std::cos(l_angle) + l_second * std::sin(l_angle);
		l_pose.m_axes[(l_axis + 2) % 3] = l_second * std::cos(l_angle) - l_first * std::sin(l_angle);
	}
	return l_pose;
}

// WIRES

// Follows the wire behind a node to the first one that isn't a transform.
static bool findEnd(Node* p_node, Node*& p_end, int& p_input)
{
	if (p_node->is(NodeKind::OBJECT))
	{
		p_end = p_node;
		p_input = 0;
		return true;
	}
	while (true)
	{
		Node* l_next = nullptr;
		for (Node* l_other : Scene::getSingleton()->m_nodes)
		{
			const auto l_found = std::find(l_other->m_inputs.begin(), l_other->m_inputs.end(), p_node);
			if (l_found != l_other->m_inputs.end())
			{
				l_next = l_other;
				p_input = (int)(l_found - l_other->m_inputs.begin());
				break;
			}
		}
		if (!l_next)
		{
			return false;
		}
		if (!l_next->is(NodeKind::TRANSFORM))
		{
			p_end = l_next;
			return true;
		}
		p_node = l_next;
	}
}

// The transforms in front of an input in the order in which they happen, and the node that they start with.
static Node* findSource(const Node* p_end, int p_input, std::vector<Node*>& p_transforms)
{
	Node* l_node = p_end->m_inputs[p_input];
	while (l_node && l_node->is(NodeKind::TRANSFORM))
	{
		p_transforms.push_back(l_node);
		l_node = l_node->m_inputs[0];
	}
	std::reverse(p_transforms.begin(), p_transforms.end());
	return l_node;
}

// How what goes into a node ends up in the world.
static Pose getPoseInWorld(Node* p_node)
{
	Pose l_pose;
	Node* l_end = p_node;
	int l_input = 0;
	while (!l_end->is(NodeKind::OBJECT) && findEnd(l_end, l_end, l_input))
	{
		std::vector<Node*> l_transforms;
		findSource(l_end, l_input, l_transforms);
		for (const Node* l_transform : l_transforms)
		{
			l_pose = l_pose.then(getPose(l_transform));
		}
	}
	return l_pose;
}

// Roughly the middle of what comes out of a node, in the space of that node.
static Vec3 getMiddleOf(const Node* p_node, std::map<const Node*, Vec3>& p_known)
{
	const auto l_known = p_known.find(p_node);
	if (l_known != p_known.end())
	{
		return l_known->second;
	}
	Vec3 l_middle;
	const std::string& l_name = p_node->m_type->m_name;
	if (p_node->is(NodeKind::SHAPE))
	{
		if (l_name == "Cylinder" || l_name == "Capsule")
		{
			l_middle = (getVector(p_node, "start") + getVector(p_node, "end")) * 0.5f;
		}
		else if (l_name == "Cone")
		{
			l_middle.y = -0.5f * getNumber(p_node, "height");
		}
	}
	else
	{
		// What gets cut out doesn't count.
		const size_t l_count = l_name == "Subtraction" ? 1 : p_node->m_inputs.size();
		int l_parts = 0;
		for (size_t i = 0; i < l_count; i++)
		{
			std::vector<Node*> l_transforms;
			if (const Node* l_source = findSource(p_node, (int)i, l_transforms))
			{
				Vec3 l_part = getMiddleOf(l_source, p_known);
				for (const Node* l_transform : l_transforms)
				{
					l_part = getPose(l_transform).place(l_part);
				}
				l_middle = l_middle + l_part;
				l_parts++;
			}
		}
		l_middle = l_middle * (1.0f / std::max(l_parts, 1));
	}
	return p_known[p_node] = l_middle;
}

// PLACEMENT

Placement::Placement(Node* p_node)
{
	Node* l_end = nullptr;
	if (p_node && findEnd(p_node, l_end, m_input) && findSource(l_end, m_input, m_transforms))
	{
		m_end = l_end;
	}
}

int Placement::findLast(const std::string& p_type) const
{
	for (int i = (int)m_transforms.size() - 1; i >= 0 && hasPose(m_transforms[i]); i--)
	{
		if (m_transforms[i]->m_type->m_name == p_type)
		{
			return i;
		}
	}
	return -1;
}

int Placement::insert(const std::string& p_type)
{
	Scene* l_scene = Scene::getSingleton();
	const bool l_isInFront = p_type != MOVE && !m_transforms.empty() && m_transforms.back()->m_type->m_name == MOVE;
	Node* l_to = l_isInFront ? m_transforms.back() : m_end;
	const int l_input = l_isInFront ? 0 : m_input;
	Node* l_from = l_to->m_inputs[l_input];

	Node* l_node = l_scene->addNode(findNodeType(p_type));
	l_scene->connect(l_from, l_node, 0);
	l_scene->connect(l_node, l_to, l_input);
	// What is to the right of it makes room.
	l_node->m_position = ImVec2(l_from->m_position.x + COLUMN_WIDTH, l_to->m_position.y);
	const float l_right = l_to->m_position.x, l_missing = l_node->m_position.x + COLUMN_WIDTH - l_right;
	for (Node* l_other : l_scene->m_nodes)
	{
		if (l_missing > 0.0f && l_other != l_node && l_other->m_position.x >= l_right)
		{
			l_other->m_position.x += l_missing;
		}
	}
	const int l_index = (int)m_transforms.size() - (l_isInFront ? 1 : 0);
	m_transforms.insert(m_transforms.begin() + l_index, l_node);
	return l_index;
}

Pose Placement::getPoseAfter(int p_transform) const
{
	Pose l_pose;
	for (size_t i = p_transform + 1; i < m_transforms.size(); i++)
	{
		l_pose = l_pose.then(getPose(m_transforms[i]));
	}
	return l_pose.then(getPoseInWorld(m_end));
}

Vec3 Placement::getMiddle() const
{
	std::map<const Node*, Vec3> l_known;
	std::vector<Node*> l_transforms;
	return getPoseAfter(-1).place(getMiddleOf(findSource(m_end, m_input, l_transforms), l_known));
}

Vec3 Placement::getAxis(int p_axis) const
{
	const int l_known = findLast(TURN[p_axis]);
	// Where a new one would go, see insert.
	const int l_index = l_known >= 0 ? l_known : (int)m_transforms.size() - 1;
	return getPoseAfter(l_index).turn(Pose().m_axes[p_axis]);
}

// Changes a number that may be moving, and then all of its motion with it.
template <typename Function>
static void change(Number& p_number, const Function& p_function)
{
	p_number.m_value = p_function(p_number.m_value);
	p_number.m_motion.m_from = p_function(p_number.m_motion.m_from);
	p_number.m_motion.m_to = p_function(p_number.m_motion.m_to);
}

static void shift(Node* p_move, const Vec3& p_by)
{
	Parameter* l_offset = findParameter(p_move->m_parameters, "offset");
	const float l_by[3] = { p_by.x, p_by.y, p_by.z };
	for (int i = 0; i < 3; i++)
	{
		change(l_offset->m_numbers[i], [&](float p_value) { return p_value + l_by[i]; });
	}
}

void Placement::move(const Vec3& p_by)
{
	int l_index = findLast(MOVE);
	if (l_index < 0)
	{
		l_index = insert(MOVE);
	}
	const Pose l_after = getPoseAfter(l_index);
	shift(m_transforms[l_index], l_after.turnBack(p_by) * (1.0f / l_after.m_scale));
}

void Placement::moveMiddle(const Vec3& p_middle, int p_after)
{
	const Vec3 l_missing = p_middle - getMiddle();
	if (length(l_missing) < 1e-5f)
	{
		return;
	}
	int l_index = findLast(MOVE);
	if (l_index <= p_after)
	{
		l_index = insert(MOVE);
	}
	const Pose l_after = getPoseAfter(l_index);
	shift(m_transforms[l_index], l_after.turnBack(l_missing) * (1.0f / l_after.m_scale));
}

void Placement::turn(int p_axis, float p_degrees)
{
	const Vec3 l_middle = getMiddle();
	int l_index = findLast(TURN[p_axis]);
	if (l_index < 0)
	{
		l_index = insert(TURN[p_axis]);
	}
	change(findParameter(m_transforms[l_index]->m_parameters, "angle")->m_numbers[0], [&](float p_value) { return p_value + p_degrees; });
	moveMiddle(l_middle, l_index);
}

void Placement::resize(float p_factor)
{
	const Vec3 l_middle = getMiddle();
	int l_index = findLast(RESIZE);
	if (l_index < 0)
	{
		l_index = insert(RESIZE);
	}
	change(findParameter(m_transforms[l_index]->m_parameters, "factor")->m_numbers[0], [&](float p_value) { return p_value * p_factor; });
	moveMiddle(l_middle, l_index);
}
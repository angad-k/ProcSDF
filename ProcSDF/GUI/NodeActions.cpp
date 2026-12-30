#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/NodeActions.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <iterator>
#include <optional>
#include "ImGUI/imgui_internal.h"
#include "Common/Clipboard.h"
#include "GUI/NodePainter.h"
#include "Scene/Extent.h"
#include "Scene/Scene.h"

// Where a wire goes.
struct Target
{
	Node* m_node;
	int m_input;
};

static std::vector<Target> findTargets(const Node* p_from)
{
	std::vector<Target> l_targets;
	for (Node* l_node : Scene::getSingleton()->m_nodes)
	{
		for (size_t i = 0; i < l_node->m_inputs.size(); i++)
		{
			if (l_node->m_inputs[i] == p_from)
			{
				l_targets.push_back({ l_node, (int)i });
			}
		}
	}
	return l_targets;
}

// Everything that a node has an influence on.
static std::vector<Node*> findBehind(const Node* p_node)
{
	std::vector<Node*> l_behind;
	std::unordered_set<const Node*> l_known = { p_node };
	std::vector<const Node*> l_waiting = { p_node };
	while (!l_waiting.empty())
	{
		const Node* l_node = l_waiting.back();
		l_waiting.pop_back();
		for (const Target& l_target : findTargets(l_node))
		{
			if (l_known.insert(l_target.m_node).second)
			{
				l_behind.push_back(l_target.m_node);
				l_waiting.push_back(l_target.m_node);
			}
		}
	}
	return l_behind;
}

static bool leadsToObject(const Node* p_node)
{
	const std::vector<Node*> l_behind = findBehind(p_node);
	return p_node->is(NodeKind::OBJECT) || std::any_of(l_behind.begin(), l_behind.end(), [](const Node* p_other) { return p_other->is(NodeKind::OBJECT); });
}

// Whether nothing but objects use what comes out of a node.
static bool isOnlyShown(const Node* p_node)
{
	const std::vector<Target> l_targets = findTargets(p_node);
	return std::all_of(l_targets.begin(), l_targets.end(), [](const Target& p_target) { return p_target.m_node->is(NodeKind::OBJECT); });
}

// The last node of the ones behind each other.
static Node* findEnd(Node* p_node)
{
	std::vector<Target> l_targets = findTargets(p_node);
	while (!l_targets.empty())
	{
		p_node = l_targets[0].m_node;
		l_targets = findTargets(p_node);
	}
	return p_node;
}

int NodeActions::findFreeInput(const Node& p_node)
{
	const auto l_input = std::find(p_node.m_inputs.begin(), p_node.m_inputs.end(), nullptr);
	return l_input == p_node.m_inputs.end() ? -1 : (int)(l_input - p_node.m_inputs.begin());
}

// PLACES

// Goes down from a position until something of this size doesn't cover any node.
static ImVec2 findFreeSpot(ImVec2 p_position, const ImVec2& p_size, const Node* p_ignored = nullptr)
{
	const float l_gap = ROW_HEIGHT - NODE_HEIGHT;
	const std::vector<Node*>& l_nodes = Scene::getSingleton()->m_nodes;
	for (size_t i = 0; i <= l_nodes.size(); i++)
	{
		const auto l_obstacle = std::find_if(l_nodes.begin(), l_nodes.end(), [&](const Node* p_node) {
			const ImVec2 l_size = NodePainter::getSize(*p_node), l_distance(l_gap * 0.5f, l_gap * 0.5f);
			return p_node != p_ignored && ImRect(p_position - l_distance, p_position + p_size + l_distance).Overlaps(ImRect(p_node->m_position, p_node->m_position + l_size));
		});
		if (l_obstacle == l_nodes.end())
		{
			break;
		}
		p_position.y = (*l_obstacle)->m_position.y + NodePainter::getSize(**l_obstacle).y + l_gap;
	}
	return p_position;
}

// Moves everything behind a node to the right until there is enough space for it.
static void makeRoomBehind(const Node* p_node)
{
	float l_move = 0.0f;
	for (const Target& l_target : findTargets(p_node))
	{
		l_move = std::max(l_move, p_node->m_position.x + COLUMN_WIDTH - l_target.m_node->m_position.x);
	}
	if (l_move > 0.0f)
	{
		for (Node* l_node : findBehind(p_node))
		{
			l_node->m_position.x += l_move;
		}
	}
}

static void placeBehind(Node* p_node, const Node* p_from)
{
	const ImVec2 l_position(p_from->m_position.x + COLUMN_WIDTH, p_from->m_position.y + (NodePainter::getSize(*p_from).y - NodePainter::getSize(*p_node).y) * 0.5f);
	p_node->m_position = l_position;
	makeRoomBehind(p_node);
	p_node->m_position = findFreeSpot(l_position, NodePainter::getSize(*p_node), p_node);
}

static void placeBefore(Node* p_node, const Node* p_to, int p_input)
{
	// The first input is wired to something above, the last one to something below.
	const float l_row = p_input - ((int)p_to->m_inputs.size() - 1) * 0.5f;
	const ImVec2 l_position(p_to->m_position.x - COLUMN_WIDTH, p_to->m_position.y + (NodePainter::getSize(*p_to).y - NODE_HEIGHT) * 0.5f + l_row * ROW_HEIGHT);
	p_node->m_position = findFreeSpot(l_position, NodePainter::getSize(*p_node), p_node);
}

// OBJECTS AND THEIR MATERIALS

// New shapes get different colors, so that it is easy to see which is which.
static const float NEW_COLORS[][3] = {
	{ 1.0f, 0.75f, 0.15f }, { 0.15f, 0.75f, 0.7f }, { 0.25f, 0.5f, 1.0f }, { 1.0f, 0.3f, 0.55f }, { 0.4f, 0.8f, 0.25f }, { 1.0f, 0.5f, 0.2f }, { 0.6f, 0.35f, 1.0f },
};

static bool hasColor(const Material& p_material, const float p_color[3])
{
	const std::vector<Number>& l_numbers = p_material.getColor().m_numbers;
	return l_numbers[0].m_value == p_color[0] && l_numbers[1].m_value == p_color[1] && l_numbers[2].m_value == p_color[2];
}

int NodeActions::addMaterial()
{
	Scene* l_scene = Scene::getSingleton();
	const float* l_color = NEW_COLORS[l_scene->m_materials.size() % IM_ARRAYSIZE(NEW_COLORS)];
	for (const float (&l_other)[3] : NEW_COLORS)
	{
		if (std::none_of(l_scene->m_materials.begin(), l_scene->m_materials.end(), [&](const Material* p_material) { return hasColor(*p_material, l_other); }))
		{
			l_color = l_other;
			break;
		}
	}
	Material* l_material = l_scene->addMaterial(getMaterialTypes()[0]);
	for (int i = 0; i < 3; i++)
	{
		l_material->getColor().m_numbers[i] = l_color[i];
	}
	return l_material->m_ID;
}

// Whether a material is still like it was when a new object got it, so that nobody misses it.
static bool isNew(const Material& p_material)
{
	return p_material.m_type == getMaterialTypes()[0] && p_material.m_name == p_material.m_type->m_label + " " + std::to_string(p_material.m_ID + 1)
		&& std::any_of(std::begin(NEW_COLORS), std::end(NEW_COLORS), [&](const float (&p_color)[3]) { return hasColor(p_material, p_color); });
}

static void deleteNode(const Node* p_node)
{
	Scene* l_scene = Scene::getSingleton();
	const bool l_isObject = p_node->is(NodeKind::OBJECT);
	const int l_materialID = p_node->m_materialID;
	l_scene->deleteNode(p_node->m_ID);
	if (l_isObject && std::none_of(l_scene->m_nodes.begin(), l_scene->m_nodes.end(), [&](const Node* p_other) {
		return p_other->is(NodeKind::OBJECT) && p_other->m_materialID == l_materialID;
	}))
	{
		const Material* l_material = l_scene->getMaterial(l_materialID);
		if (l_material->m_ID == l_materialID && isNew(*l_material))
		{
			l_scene->deleteMaterial(l_materialID);
		}
	}
}

static Node* addObject()
{
	const int l_materialID = NodeActions::addMaterial();
	Node* l_object = Scene::getSingleton()->addNode(findNodeType("Object node"));
	l_object->m_materialID = l_materialID;
	return l_object;
}

int NodeActions::show(int p_ID)
{
	Scene* l_scene = Scene::getSingleton();
	Node* l_end = findEnd(l_scene->getNode(p_ID));
	if (l_end->is(NodeKind::OBJECT))
	{
		return l_end->m_ID;
	}
	Node* l_object = addObject();
	l_scene->connect(l_end, l_object, 0);
	placeBehind(l_object, l_end);
	return l_object->m_ID;
}

std::unordered_set<int> NodeActions::findShown()
{
	std::unordered_set<int> l_shown;
	std::vector<const Node*> l_waiting;
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (l_node->is(NodeKind::OBJECT) && l_node->m_inputs[0])
		{
			l_shown.insert(l_node->m_ID);
			l_waiting.push_back(l_node);
		}
	}
	while (!l_waiting.empty())
	{
		const Node* l_node = l_waiting.back();
		l_waiting.pop_back();
		for (const Node* l_input : l_node->m_inputs)
		{
			if (l_input && l_shown.insert(l_input->m_ID).second)
			{
				l_waiting.push_back(l_input);
			}
		}
	}
	return l_shown;
}

// WIRES

void NodeActions::connect(int p_from, int p_to, int p_input)
{
	Scene* l_scene = Scene::getSingleton();
	Node* l_from = l_scene->getNode(p_from);
	Node* l_to = l_scene->getNode(p_to);
	const std::vector<Target> l_targets = findTargets(l_from);
	const bool l_isOnlyShown = isOnlyShown(l_from);
	if (!l_scene->connect(l_from, l_to, p_input) || l_to->is(NodeKind::OBJECT) || !l_isOnlyShown)
	{
		return;
	}
	// So far only objects showed this node. Now it is a part of something else, and would be in the picture twice.
	const bool l_isShown = leadsToObject(l_to);
	Node* l_end = findEnd(l_to);
	for (const Target& l_target : l_targets)
	{
		if (l_isShown)
		{
			deleteNode(l_target.m_node);
		}
		else
		{
			l_scene->connect(l_end, l_target.m_node, 0);
			placeBehind(l_target.m_node, l_end);
		}
	}
}

void NodeActions::moveWire(int p_oldTo, int p_oldInput, int p_to, int p_input)
{
	Scene* l_scene = Scene::getSingleton();
	Node* l_oldTo = l_scene->getNode(p_oldTo);
	const Node* l_from = l_oldTo->m_inputs[p_oldInput];
	// connect takes care of an object that is the only one to show this node.
	if (!l_oldTo->is(NodeKind::OBJECT) || l_scene->getNode(p_to)->is(NodeKind::OBJECT) || !isOnlyShown(l_from))
	{
		l_scene->disconnect(l_oldTo, p_oldInput);
	}
	connect(l_from->m_ID, p_to, p_input);
}

bool NodeActions::canInsert(int p_ID)
{
	const Node* l_node = Scene::getSingleton()->getNode(p_ID);
	return l_node && !l_node->is(NodeKind::OBJECT) && findFreeInput(*l_node) == 0 && isOnlyShown(l_node);
}

void NodeActions::insert(int p_ID, int p_to, int p_input)
{
	Scene* l_scene = Scene::getSingleton();
	Node* l_node = l_scene->getNode(p_ID);
	Node* l_to = l_scene->getNode(p_to);
	Node* l_from = l_to->m_inputs[p_input];
	if (!l_from || !l_scene->connect(l_from, l_node, 0))
	{
		return;
	}
	// It doesn't need an object of its own anymore.
	for (const Target& l_target : findTargets(l_node))
	{
		deleteNode(l_target.m_node);
	}
	l_scene->connect(l_node, l_to, p_input);
	makeRoomBehind(l_from);
	makeRoomBehind(l_node);
}

// ADDING

// The node that still waits for a shape: the selected one, one behind that, or the only one that there is.
static Node* findWaiting(Node* p_selected)
{
	std::vector<Node*> l_nodes;
	if (p_selected)
	{
		l_nodes = findBehind(p_selected);
		l_nodes.insert(l_nodes.begin(), p_selected);
	}
	for (Node* l_node : l_nodes)
	{
		if (NodeActions::findFreeInput(*l_node) >= 0)
		{
			return l_node;
		}
	}
	Node* l_waiting = nullptr;
	for (Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (NodeActions::findFreeInput(*l_node) >= 0)
		{
			if (l_waiting)
			{
				return nullptr;
			}
			l_waiting = l_node;
		}
	}
	return l_waiting;
}

// Puts a new node right behind another one.
static void addModifier(Node* p_node, Node* p_from)
{
	Scene* l_scene = Scene::getSingleton();
	const std::vector<Target> l_targets = findTargets(p_from);
	l_scene->connect(p_from, p_node, 0);
	for (const Target& l_target : l_targets)
	{
		l_scene->connect(p_node, l_target.m_node, l_target.m_input);
	}
	placeBehind(p_node, p_from);
}

// The box of what comes out of a node. Nobody knows how big shapes with own code are, but the one that people start with
// fits into this guess.
static Extent guessExtent(Node* p_node)
{
	Extent l_extent = getExtent(p_node);
	if (p_node->is(NodeKind::SHAPE) && p_node->m_type->m_isCustom)
	{
		std::fill_n(l_extent.m_min, 3, -1.1f);
		std::fill_n(l_extent.m_max, 3, 1.1f);
	}
	else if (p_node->is(NodeKind::OBJECT) && p_node->m_inputs[0])
	{
		return guessExtent(p_node->m_inputs[0]);
	}
	else if (!p_node->m_type->m_isCustom && p_node->m_type->m_name == "Translation" && p_node->m_inputs[0])
	{
		l_extent = guessExtent(p_node->m_inputs[0]);
		const Parameter* l_offset = findParameter(p_node->m_parameters, "offset");
		for (int i = 0; i < 3; i++)
		{
			l_extent.m_min[i] += l_offset->m_numbers[i].m_value;
			l_extent.m_max[i] += l_offset->m_numbers[i].m_value;
		}
	}
	return l_extent;
}

// The axis that goes to the left and right in the picture, and whether forward on it is to the right.
static int findSideways(bool& p_isForward)
{
	float l_rotation[9];
	Scene::getSingleton()->m_camera.getRotation(l_rotation);
	const int l_axis = std::fabs(l_rotation[0]) >= std::fabs(l_rotation[2]) ? 0 : 2;
	p_isForward = l_rotation[l_axis] >= 0.0f;
	return l_axis;
}

// The boxes of everything in the picture, without the objects in p_ignored.
static std::vector<Extent> findExtents(const std::unordered_set<const Node*>& p_ignored = {})
{
	const ExtentMemory l_memory;
	std::vector<Extent> l_extents;
	for (Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (l_node->is(NodeKind::OBJECT) && l_node->m_inputs[0] && !p_ignored.count(l_node))
		{
			l_extents.push_back(guessExtent(l_node));
		}
	}
	return l_extents;
}

// Whether something new belongs beside this. It can also stand on a floor or be in a room together with the camera, and
// nothing is beside something endless.
static bool hasSides(const Extent& p_other, const Extent& p_new)
{
	const auto l_isWide = [&](int p_side) { return p_other.getReach(p_side) > 3.0f * p_new.getReach(p_side); };
	const bool l_isFloor = l_isWide(0) && l_isWide(2) && p_other.m_max[1] < p_new.getMiddle(1);
	const float* l_eye = Scene::getSingleton()->m_camera.m_origin;
	bool l_isRoom = true, l_isEndless = false;
	for (int i = 0; i < 3; i++)
	{
		l_isRoom &= l_eye[i] > p_other.m_min[i] && l_eye[i] < p_other.m_max[i];
		l_isEndless |= p_other.isEndless(i);
	}
	return !l_isEndless && !l_isFloor && !l_isRoom;
}

// How far something new has to move along an axis so that it is beside the others instead of inside of them. If there is
// space on both sides, it goes to the one that p_isForward says.
static float findFreePlace(const Extent& p_new, const std::vector<Extent>& p_others, int p_axis, bool p_isForward)
{
	if (p_new.isEndless(p_axis))
	{
		return 0.0f;
	}
	const auto l_overlaps = [&](const Extent& p_other, int p_side, float p_place, float p_distance) {
		return p_new.m_min[p_side] + p_place < p_other.m_max[p_side] + p_distance && p_new.m_max[p_side] + p_place > p_other.m_min[p_side] - p_distance;
	};
	// Things that only touch are fine.
	const float l_touching = -0.001f;
	std::vector<Extent> l_obstacles;
	std::copy_if(p_others.begin(), p_others.end(), std::back_inserter(l_obstacles), [&](const Extent& p_other) {
		return hasSides(p_other, p_new) && l_overlaps(p_other, 1, 0.0f, l_touching) && l_overlaps(p_other, 2 - p_axis, 0.0f, l_touching);
	});

	// The closest one is always right next to something. These are round numbers, because people see them.
	const float l_gap = 0.25f, l_step = 0.05f;
	std::vector<float> l_places = { 0.0f };
	for (const Extent& l_obstacle : l_obstacles)
	{
		l_places.push_back(std::ceil((l_obstacle.m_max[p_axis] + l_gap - p_new.m_min[p_axis]) / l_step - 0.01f) * l_step);
		l_places.push_back(std::floor((l_obstacle.m_min[p_axis] - l_gap - p_new.m_max[p_axis]) / l_step + 0.01f) * l_step);
	}
	std::sort(l_places.begin(), l_places.end(), [&](float p_first, float p_second) {
		const float l_difference = std::fabs(p_first) - std::fabs(p_second);
		return std::fabs(l_difference) > 0.5f * l_step ? l_difference < 0.0f : p_isForward ? p_first > p_second : p_first < p_second;
	});
	const auto l_place = std::find_if(l_places.begin(), l_places.end(), [&](float p_place) {
		return std::none_of(l_obstacles.begin(), l_obstacles.end(), [&](const Extent& p_other) {
			return l_overlaps(p_other, p_axis, p_place, p_place == 0.0f ? l_touching : l_gap - l_step);
		});
	});
	return l_place == l_places.end() ? 0.0f : *l_place;
}

static int addShape(const NodeTypePointer& p_type, Node* p_selected, const ImVec2& p_position)
{
	Scene* l_scene = Scene::getSingleton();
	Node* l_waiting = findWaiting(p_selected);
	Node* l_shape = l_scene->addNode(p_type);
	if (l_waiting)
	{
		const int l_input = NodeActions::findFreeInput(*l_waiting);
		l_scene->connect(l_shape, l_waiting, l_input);
		placeBefore(l_shape, l_waiting, l_input);
		return l_shape->m_ID;
	}

	// The object goes next to it, and in between them what moves it away from the others.
	bool l_isForward;
	const int l_axis = findSideways(l_isForward);
	const float l_place = findFreePlace(guessExtent(l_shape), findExtents(), l_axis, l_isForward);
	const float l_width = (l_place == 0.0f ? 1.0f : 2.0f) * COLUMN_WIDTH + NODE_WIDTH;
	l_shape->m_position = findFreeSpot(p_position, ImVec2(l_width, NodePainter::getSize(*l_shape).y), l_shape);
	NodeActions::show(l_shape->m_ID);
	if (l_place != 0.0f)
	{
		Node* l_move = l_scene->addNode(findNodeType("Translation"));
		findParameter(l_move->m_parameters, "offset")->m_numbers[l_axis] = l_place;
		addModifier(l_move, l_shape);
	}
	return l_shape->m_ID;
}

// The shapes that someone means who selected these: what the objects show, and without those that others already use.
static std::vector<Node*> findShapes(const std::vector<Node*>& p_nodes)
{
	std::vector<Node*> l_shapes;
	std::unordered_set<const Node*> l_known = { nullptr };
	for (Node* l_node : p_nodes)
	{
		Node* l_shape = l_node->is(NodeKind::OBJECT) ? l_node->m_inputs[0] : l_node;
		if (l_known.insert(l_shape).second)
		{
			l_shapes.push_back(l_shape);
		}
	}
	l_shapes.erase(std::remove_if(l_shapes.begin(), l_shapes.end(), [&](const Node* p_shape) {
		const std::vector<Node*> l_behind = findBehind(p_shape);
		return std::any_of(l_behind.begin(), l_behind.end(), [&](const Node* p_other) { return l_known.count(p_other); });
	}), l_shapes.end());
	return l_shapes;
}

// Makes one shape out of several, with an operation for every two of them.
static int combine(const NodeTypePointer& p_type, const std::vector<Node*>& p_shapes)
{
	Node* l_result = p_shapes[0];
	for (size_t i = 1; i < p_shapes.size(); i++)
	{
		Node* l_node = Scene::getSingleton()->addNode(p_type);
		const ImVec2 l_from = l_result->m_position, l_other = p_shapes[i]->m_position;
		addModifier(l_node, l_result);
		NodeActions::connect(p_shapes[i]->m_ID, l_node->m_ID, 1);
		l_node->m_position = ImVec2(std::max(l_from.x, l_other.x) + COLUMN_WIDTH, (l_from.y + l_other.y) * 0.5f);
		makeRoomBehind(l_node);
		l_node->m_position = findFreeSpot(l_node->m_position, NodePainter::getSize(*l_node), l_node);
		l_result = l_node;
	}
	NodeActions::show(l_result->m_ID);
	for (const Target& l_target : findTargets(l_result))
	{
		if (l_target.m_node->is(NodeKind::OBJECT))
		{
			placeBehind(l_target.m_node, l_result);
		}
	}
	return l_result->m_ID;
}

int NodeActions::add(const NodeTypePointer& p_type, const std::vector<int>& p_selection, const ImVec2& p_position)
{
	Scene* l_scene = Scene::getSingleton();
	std::vector<Node*> l_selected;
	for (int l_ID : p_selection)
	{
		l_selected.push_back(l_scene->getNode(l_ID));
	}
	if (p_type->m_inputs.empty())
	{
		return addShape(p_type, l_selected.size() == 1 ? l_selected[0] : nullptr, p_position);
	}

	if (l_selected.empty() && p_type->m_kind != NodeKind::OBJECT)
	{
		// Without a selection it is still clear what is meant if there is only one object, or two of them to combine.
		std::copy_if(l_scene->m_nodes.begin(), l_scene->m_nodes.end(), std::back_inserter(l_selected), [](const Node* p_node) { return p_node->is(NodeKind::OBJECT); });
		if (l_selected.size() > p_type->m_inputs.size())
		{
			l_selected.clear();
		}
	}
	if (l_selected.size() > 1)
	{
		l_selected = findShapes(l_selected);
	}
	if (l_selected.size() > 1 && p_type->m_inputs.size() > 1)
	{
		return combine(p_type, l_selected);
	}

	Node* l_node = l_scene->addNode(p_type);
	l_node->m_position = p_position;

	// A transform goes behind the last one of them.
	Node* l_from = nullptr;
	for (Node* l_other : l_selected)
	{
		l_from = !l_from || l_other->m_position.x > l_from->m_position.x ? l_other : l_from;
	}
	if (l_from && l_from->is(NodeKind::OBJECT) && p_type->m_kind != NodeKind::OBJECT)
	{
		// Nothing can go behind an object, so this goes in front of it.
		Node* l_object = l_from;
		l_from = l_object->m_inputs[0];
		if (!l_from)
		{
			l_scene->connect(l_node, l_object, 0);
			placeBefore(l_node, l_object, 0);
			return l_node->m_ID;
		}
		l_scene->connect(l_from, l_node, 0);
		l_scene->connect(l_node, l_object, 0);
		placeBehind(l_node, l_from);
	}
	else if (l_from && p_type->m_kind == NodeKind::OBJECT)
	{
		l_scene->connect(l_from, l_node, 0);
		placeBehind(l_node, l_from);
	}
	else if (l_from)
	{
		addModifier(l_node, l_from);
		show(l_node->m_ID);
	}
	else
	{
		l_node->m_position = findFreeSpot(p_position, NodePainter::getSize(*l_node), l_node);
	}
	if (l_node->is(NodeKind::OBJECT))
	{
		l_node->m_materialID = addMaterial();
	}
	return l_node->m_ID;
}

int NodeActions::addBehind(const NodeTypePointer& p_type, int p_from, const ImVec2& p_position)
{
	Node* l_node = Scene::getSingleton()->addNode(p_type);
	const int l_ID = l_node->m_ID;
	l_node->m_position = p_position - NodePainter::getInputPin(*l_node, 0);
	connect(p_from, l_ID, 0);
	if (l_node->is(NodeKind::OBJECT))
	{
		l_node->m_materialID = addMaterial();
	}
	else
	{
		show(l_ID);
	}
	return l_ID;
}

int NodeActions::addBefore(const NodeTypePointer& p_type, int p_to, int p_input, const ImVec2& p_position)
{
	Node* l_node = Scene::getSingleton()->addNode(p_type);
	l_node->m_position = p_position - NodePainter::getOutputPin(*l_node);
	connect(l_node->m_ID, p_to, p_input);
	return l_node->m_ID;
}

int NodeActions::addBetween(const NodeTypePointer& p_type, int p_to, int p_input)
{
	Node* l_node = Scene::getSingleton()->addNode(p_type);
	const Node* l_from = Scene::getSingleton()->getNode(p_to)->m_inputs[p_input];
	insert(l_node->m_ID, p_to, p_input);
	placeBehind(l_node, l_from);
	return l_node->m_ID;
}

// REMOVING AND COPYING

void NodeActions::remove(const std::vector<int>& p_IDs)
{
	Scene* l_scene = Scene::getSingleton();
	std::unordered_set<const Node*> l_removed;
	for (int l_ID : p_IDs)
	{
		l_removed.insert(l_scene->getNode(l_ID));
	}

	std::unordered_set<Node*> l_emptyObjects;
	for (Node* l_node : l_scene->m_nodes)
	{
		for (size_t i = 0; i < l_node->m_inputs.size() && !l_removed.count(l_node); i++)
		{
			Node* l_from = l_node->m_inputs[i];
			if (!l_from || !l_removed.count(l_from))
			{
				continue;
			}
			while (l_from && l_removed.count(l_from))
			{
				const auto l_input = std::find_if(l_from->m_inputs.begin(), l_from->m_inputs.end(), [](const Node* p_input) { return p_input != nullptr; });
				l_from = l_input == l_from->m_inputs.end() ? nullptr : *l_input;
			}
			if (l_from)
			{
				l_scene->connect(l_from, l_node, (int)i);
			}
			else if (l_node->is(NodeKind::OBJECT))
			{
				// Nobody needs an object that shows nothing.
				l_emptyObjects.insert(l_node);
			}
		}
	}
	l_removed.insert(l_emptyObjects.begin(), l_emptyObjects.end());
	for (const Node* l_node : l_removed)
	{
		deleteNode(l_node);
	}
}

// Copies of only a part of the nodes may need objects of their own.
static std::vector<int> showAll(std::vector<int> p_IDs)
{
	const size_t l_count = p_IDs.size();
	for (size_t i = 0; i < l_count; i++)
	{
		const Node* l_node = Scene::getSingleton()->getNode(p_IDs[i]);
		if (!l_node->is(NodeKind::OBJECT) && findTargets(l_node).empty())
		{
			p_IDs.push_back(NodeActions::show(l_node->m_ID));
		}
	}
	return p_IDs;
}

static ImRect getBounds(const std::vector<int>& p_IDs)
{
	ImRect l_bounds(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
	for (int l_ID : p_IDs)
	{
		const Node* l_node = Scene::getSingleton()->getNode(l_ID);
		l_bounds.Add(l_node->m_position);
		l_bounds.Add(l_node->m_position + NodePainter::getSize(*l_node));
	}
	return l_bounds;
}

static void moveNodes(const std::vector<int>& p_IDs, const ImVec2& p_distance)
{
	for (int l_ID : p_IDs)
	{
		Node* l_node = Scene::getSingleton()->getNode(l_ID);
		l_node->m_position += p_distance;
	}
}

// Moves what comes out of a node, for the objects that show it. Returns the ID of the node that does it.
static int moveShape(Node* p_shape, int p_axis, float p_distance)
{
	if (p_shape->m_type->m_name == "Translation" && isOnlyShown(p_shape))
	{
		// Without the last decimals, which only come from adding.
		const auto l_add = [&](float p_number) { return std::round((p_number + p_distance) * 10000.0f) / 10000.0f; };
		Number& l_number = findParameter(p_shape->m_parameters, "offset")->m_numbers[p_axis];
		l_number.m_value = l_add(l_number.m_value);
		if (l_number.isMoving())
		{
			l_number.m_motion.m_from = l_add(l_number.m_motion.m_from);
			l_number.m_motion.m_to = l_add(l_number.m_motion.m_to);
		}
		return p_shape->m_ID;
	}
	Scene* l_scene = Scene::getSingleton();
	Node* l_move = l_scene->addNode(findNodeType("Translation"));
	findParameter(l_move->m_parameters, "offset")->m_numbers[p_axis] = p_distance;
	const std::vector<Target> l_targets = findTargets(p_shape);
	l_scene->connect(p_shape, l_move, 0);
	for (const Target& l_target : l_targets)
	{
		if (l_target.m_node->is(NodeKind::OBJECT))
		{
			l_scene->connect(l_move, l_target.m_node, l_target.m_input);
		}
	}
	placeBehind(l_move, p_shape);
	return l_move->m_ID;
}

// Moves copies out of what is in the picture already, all of them by the same distance. Returns their IDs together with those
// of new nodes.
static std::vector<int> moveBeside(std::vector<int> p_IDs)
{
	std::unordered_set<const Node*> l_copies;
	std::vector<Node*> l_shapes;
	std::optional<Extent> l_all;
	{
		const ExtentMemory l_memory;
		for (int l_ID : p_IDs)
		{
			Node* l_node = Scene::getSingleton()->getNode(l_ID);
			l_copies.insert(l_node);
			if (!l_node->is(NodeKind::OBJECT) || !l_node->m_inputs[0])
			{
				continue;
			}
			const Extent l_extent = guessExtent(l_node);
			bool l_hasSize = true;
			for (int i = 0; i < 3; i++)
			{
				l_hasSize &= !l_extent.isEndless(i) && l_extent.m_min[i] <= l_extent.m_max[i];
			}
			if (!l_hasSize)
			{
				continue;
			}
			if (std::find(l_shapes.begin(), l_shapes.end(), l_node->m_inputs[0]) == l_shapes.end())
			{
				l_shapes.push_back(l_node->m_inputs[0]);
			}
			if (!l_all)
			{
				l_all = l_extent;
			}
			for (int i = 0; i < 3; i++)
			{
				l_all->m_min[i] = std::min(l_all->m_min[i], l_extent.m_min[i]);
				l_all->m_max[i] = std::max(l_all->m_max[i], l_extent.m_max[i]);
			}
		}
	}
	if (!l_all)
	{
		return p_IDs;
	}
	bool l_isForward;
	const int l_axis = findSideways(l_isForward);
	const float l_distance = findFreePlace(*l_all, findExtents(l_copies), l_axis, l_isForward);
	if (l_distance != 0.0f)
	{
		for (Node* l_shape : l_shapes)
		{
			const int l_ID = moveShape(l_shape, l_axis, l_distance);
			if (l_ID != l_shape->m_ID)
			{
				p_IDs.push_back(l_ID);
			}
		}
	}
	return p_IDs;
}

// Finishes copies far away from the other nodes, so that they don't get in the way of each other.
static std::vector<int> finishCopies(const std::vector<int>& p_IDs)
{
	moveNodes(p_IDs, ImVec2(1e5f, 0.0f));
	return moveBeside(showAll(p_IDs));
}

std::vector<int> NodeActions::duplicate(const std::vector<int>& p_IDs)
{
	if (p_IDs.empty())
	{
		return {};
	}
	const std::vector<int> l_copies = finishCopies(Clipboard::paste(Clipboard::copy(p_IDs), ImVec2(0.0f, 0.0f)));
	// Right below the originals.
	const ImRect l_bounds = getBounds(l_copies);
	moveNodes(l_copies, findFreeSpot(getBounds(p_IDs).Min, l_bounds.GetSize()) - l_bounds.Min);
	return l_copies;
}

std::vector<int> NodeActions::paste(const std::string& p_text, const ImVec2& p_middle)
{
	std::vector<int> l_copies = Clipboard::paste(p_text, p_middle);
	if (l_copies.empty())
	{
		return {};
	}
	l_copies = finishCopies(l_copies);
	const ImRect l_bounds = getBounds(l_copies);
	moveNodes(l_copies, findFreeSpot(p_middle - l_bounds.GetSize() * 0.5f, l_bounds.GetSize()) - l_bounds.Min);
	return l_copies;
}

void NodeActions::arrange(const std::vector<int>& p_IDs)
{
	if (p_IDs.empty())
	{
		return;
	}
	std::vector<Node*> l_nodes;
	for (int l_ID : p_IDs)
	{
		l_nodes.push_back(Scene::getSingleton()->getNode(l_ID));
	}
	const ImVec2 l_middle = getBounds(p_IDs).GetCenter();
	Scene::getSingleton()->arrangeNodes(l_nodes);
	const ImVec2 l_move = l_middle - getBounds(p_IDs).GetCenter();
	moveNodes(p_IDs, ImVec2(std::round(l_move.x), std::round(l_move.y)));
}

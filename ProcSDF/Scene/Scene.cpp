#include "Scene/Scene.h"
#include <algorithm>
#include <functional>
#include <set>
#include <stdexcept>
#include <unordered_set>

Scene* Scene::s_scene = nullptr;

Scene::~Scene()
{
	for (Node* l_node : m_nodes)
	{
		delete l_node;
	}
	for (Material* l_material : m_materials)
	{
		delete l_material;
	}
}

void Scene::replaceSingleton(Scene* p_scene)
{
	if (p_scene != s_scene)
	{
		delete s_scene;
		s_scene = p_scene;
	}
	s_scene->markChanged();
}

Node* Scene::addNode(const NodeTypePointer& p_type)
{
	int l_ID = 0;
	while (m_nodesByID.count(l_ID))
	{
		l_ID++;
	}
	return addNode(p_type, l_ID);
}

Node* Scene::addNode(const NodeTypePointer& p_type, int p_ID)
{
	if (p_ID < 0 || m_nodesByID.count(p_ID))
	{
		throw std::runtime_error("two nodes have the same ID");
	}
	Node* l_node = new Node(p_type);
	l_node->m_ID = p_ID;
	m_nodes.push_back(l_node);
	m_nodesByID[p_ID] = l_node;
	m_hasChanged = true;
	return l_node;
}

void Scene::deleteNode(int p_ID)
{
	Node* l_node = getNode(p_ID);
	if (!l_node)
	{
		return;
	}
	for (Node* l_other : m_nodes)
	{
		std::replace(l_other->m_inputs.begin(), l_other->m_inputs.end(), l_node, (Node*)nullptr);
	}
	m_nodes.erase(std::find(m_nodes.begin(), m_nodes.end(), l_node));
	m_nodesByID.erase(p_ID);
	delete l_node;
	m_hasChanged = true;
}

Node* Scene::getNode(int p_ID) const
{
	const auto l_entry = m_nodesByID.find(p_ID);
	return l_entry == m_nodesByID.end() ? nullptr : l_entry->second;
}

bool Scene::canConnect(const Node* p_from, const Node* p_to, int p_input) const
{
	if (!p_from || !p_to || p_from->is(NodeKind::OBJECT) || p_input < 0 || p_input >= (int)p_to->m_inputs.size())
	{
		return false;
	}
	// It would go around in a circle if the start of the wire already needs what is at its end.
	std::unordered_set<const Node*> l_visited = { p_from };
	std::vector<const Node*> l_waiting = { p_from };
	while (!l_waiting.empty())
	{
		const Node* l_node = l_waiting.back();
		l_waiting.pop_back();
		if (l_node == p_to)
		{
			return false;
		}
		for (const Node* l_input : l_node->m_inputs)
		{
			if (l_input && l_visited.insert(l_input).second)
			{
				l_waiting.push_back(l_input);
			}
		}
	}
	return true;
}

bool Scene::connect(Node* p_from, Node* p_to, int p_input)
{
	if (!canConnect(p_from, p_to, p_input))
	{
		return false;
	}
	p_to->m_inputs[p_input] = p_from;
	m_hasChanged = true;
	return true;
}

void Scene::disconnect(Node* p_to, int p_input)
{
	p_to->m_inputs.at(p_input) = nullptr;
	m_hasChanged = true;
}

void Scene::arrangeNodes()
{
	// Column 0 has what isn't wired into anything, like objects. Every other node goes left of all that it is wired into.
	std::map<const Node*, int> l_columns;
	for (bool l_hasMoved = true; l_hasMoved;)
	{
		l_hasMoved = false;
		for (const Node* l_node : m_nodes)
		{
			const int l_column = l_columns[l_node] + 1;
			for (const Node* l_input : l_node->m_inputs)
			{
				if (l_input && l_columns[l_input] < l_column)
				{
					l_columns[l_input] = l_column;
					l_hasMoved = true;
				}
			}
		}
	}

	// Walking back from there gives an order in which few wires cross.
	std::vector<Node*> l_ordered;
	std::set<const Node*> l_visited;
	const std::function<void(Node*)> l_visit = [&](Node* p_node) {
		if (p_node && l_visited.insert(p_node).second)
		{
			l_ordered.push_back(p_node);
			for (Node* l_input : p_node->m_inputs)
			{
				l_visit(l_input);
			}
		}
	};
	int l_lastColumn = 0;
	for (Node* l_node : m_nodes)
	{
		l_lastColumn = std::max(l_lastColumn, l_columns[l_node]);
		if (l_columns[l_node] == 0)
		{
			l_visit(l_node);
		}
	}

	std::map<int, float> l_heights;
	for (Node* l_node : l_ordered)
	{
		float& l_height = l_heights[l_columns[l_node]];
		l_node->m_position = ImVec2(COLUMN_WIDTH * (l_lastColumn - l_columns[l_node]), l_height);
		l_height += ROW_HEIGHT;
	}
}

Material* Scene::addMaterial(const MaterialTypePointer& p_type)
{
	int l_ID = 0;
	while (std::any_of(m_materials.begin(), m_materials.end(), [&](const Material* p_other) { return p_other->m_ID == l_ID; }))
	{
		l_ID++;
	}
	return addMaterial(p_type, l_ID);
}

Material* Scene::addMaterial(const MaterialTypePointer& p_type, int p_ID)
{
	if (p_ID < 0 || std::any_of(m_materials.begin(), m_materials.end(), [&](const Material* p_other) { return p_other->m_ID == p_ID; }))
	{
		throw std::runtime_error("two materials have the same ID");
	}
	Material* l_material = new Material(p_type);
	l_material->m_ID = p_ID;
	l_material->m_name = p_type->m_label + " " + std::to_string(p_ID + 1);
	m_materials.push_back(l_material);
	m_hasChanged = true;
	return l_material;
}

void Scene::deleteMaterial(int p_ID)
{
	const auto l_material = std::find_if(m_materials.begin(), m_materials.end(), [&](const Material* p_other) { return p_other->m_ID == p_ID; });
	if (l_material == m_materials.end() || m_materials.size() == 1)
	{
		return;
	}
	delete *l_material;
	m_materials.erase(l_material);
	for (Node* l_node : m_nodes)
	{
		if (l_node->m_materialID == p_ID)
		{
			l_node->m_materialID = m_materials[0]->m_ID;
		}
	}
	m_hasChanged = true;
}

Material* Scene::getMaterial(int p_ID) const
{
	for (Material* l_material : m_materials)
	{
		if (l_material->m_ID == p_ID)
		{
			return l_material;
		}
	}
	return m_materials[0];
}

NodeTypePointer Scene::addCustomNode(const std::string& p_code)
{
	const NodeTypePointer l_type = makeCustomNodeType(p_code);
	if (l_type)
	{
		m_customNodes[l_type->m_name] = p_code;
		m_hasChanged = true;
	}
	return l_type;
}

MaterialTypePointer Scene::addCustomMaterial(const std::string& p_code)
{
	const MaterialTypePointer l_type = makeCustomMaterialType(p_code);
	if (l_type)
	{
		m_customMaterials[l_type->m_name] = p_code;
		m_hasChanged = true;
	}
	return l_type;
}

Parameter& Scene::getSetting(const std::string& p_group, const std::string& p_key)
{
	for (SettingGroup& l_group : m_settings)
	{
		if (l_group.m_key == p_group)
		{
			if (Parameter* l_parameter = findParameter(l_group.m_parameters, p_key))
			{
				return *l_parameter;
			}
		}
	}
	throw std::logic_error("there is no setting " + p_group + "." + p_key);
}

float Scene::getSettingNumber(const std::string& p_group, const std::string& p_key) const
{
	return const_cast<Scene*>(this)->getSetting(p_group, p_key).m_numbers[0].get();
}

bool Scene::hasMotion() const
{
	const auto l_hasMotion = [](const std::vector<Parameter>& p_parameters) {
		return std::any_of(p_parameters.begin(), p_parameters.end(), [](const Parameter& p_parameter) { return p_parameter.isMoving(); });
	};
	return std::any_of(m_nodes.begin(), m_nodes.end(), [&](const Node* p_node) { return l_hasMotion(p_node->m_parameters); })
		|| std::any_of(m_materials.begin(), m_materials.end(), [&](const Material* p_material) { return l_hasMotion(p_material->m_parameters); })
		|| std::any_of(m_settings.begin(), m_settings.end(), [&](const SettingGroup& p_group) { return l_hasMotion(p_group.m_parameters); });
}

bool Scene::takeChange()
{
	const bool l_hasChanged = m_hasChanged;
	m_hasChanged = false;
	return l_hasChanged;
}

#include "GUI/NodeGraph.h"
#include <algorithm>
#include <functional>
#include <stdexcept>
#include "Common/custom.h"
#include "GUI/Nodes/FinalNode.h"
#include "GUI/Nodes/ObjectNode.h"
#include "GUI/Nodes/PrimitiveNodes.h"
#include "Rendering/Materials/Diffuse.h"
#include "Rendering/ShaderGenerator.h"

NodeGraph::~NodeGraph()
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

void NodeGraph::replaceSingleton(NodeGraph* p_nodeGraph)
{
	delete s_nodeGraph;
	s_nodeGraph = p_nodeGraph;
}

void NodeGraph::initialize()
{
	addMaterial(new Diffuse());

	SphereNode* l_sphere = new SphereNode();
	l_sphere->m_floats[0].m_value = 2.0f;
	addNode(l_sphere);
	addNode(new FinalNode());
	ObjectNode* l_object = new ObjectNode();
	addNode(l_object);

	addLink(l_sphere->m_outputIDs[0], l_object->m_inputIDs[0]);
	addLink(l_object->m_outputIDs[0], m_finalNode->m_inputIDs[0]);
	arrangeNodes();
}

int NodeGraph::allocateID(Node* p_node)
{
	int l_ID = 0;
	while (m_allocatedIDs.count(l_ID))
	{
		l_ID++;
	}
	m_allocatedIDs[l_ID] = p_node;
	return l_ID;
}

void NodeGraph::addNode(Node* p_node)
{
	p_node->m_ID = allocateID(p_node);
	for (size_t i = 0; i < p_node->m_inputPins.size(); i++)
	{
		p_node->m_inputIDs.push_back(allocateID(p_node));
	}
	for (size_t i = 0; i < p_node->m_outputPins.size(); i++)
	{
		p_node->m_outputIDs.push_back(allocateID(p_node));
	}
	m_nodes.push_back(p_node);
	if (p_node->checkIfFinal())
	{
		m_finalNode = p_node;
	}
	m_dirty = true;
}

void NodeGraph::addNode(Node* p_node, int p_ID, const std::vector<int>& p_inputIDs, const std::vector<int>& p_outputIDs)
{
	// From here on the graph owns the node, also when the IDs turn out to be wrong.
	m_nodes.push_back(p_node);

	std::vector<int> l_IDs = { p_ID };
	l_IDs.insert(l_IDs.end(), p_inputIDs.begin(), p_inputIDs.end());
	l_IDs.insert(l_IDs.end(), p_outputIDs.begin(), p_outputIDs.end());
	for (int l_ID : l_IDs)
	{
		if (l_ID < 0 || !m_allocatedIDs.emplace(l_ID, p_node).second)
		{
			throw std::runtime_error("two things in the graph have the same ID");
		}
	}
	if (p_inputIDs.size() != p_node->m_inputPins.size() || p_outputIDs.size() != p_node->m_outputPins.size())
	{
		throw std::runtime_error("a node has the wrong number of pins");
	}

	p_node->m_ID = p_ID;
	p_node->m_inputIDs = p_inputIDs;
	p_node->m_outputIDs = p_outputIDs;
	if (p_node->checkIfFinal())
	{
		m_finalNode = p_node;
	}
	m_dirty = true;
}

void NodeGraph::deleteNode(int p_ID)
{
	Node* l_node = getNode(p_ID);
	if (!l_node || l_node->checkIfFinal())
	{
		return;
	}

	m_links.erase(std::remove_if(m_links.begin(), m_links.end(), [&](const std::pair<int, int>& p_link) {
		return getNode(p_link.first) == l_node || getNode(p_link.second) == l_node;
	}), m_links.end());
	for (auto l_entry = m_allocatedIDs.begin(); l_entry != m_allocatedIDs.end();)
	{
		l_entry = l_entry->second == l_node ? m_allocatedIDs.erase(l_entry) : std::next(l_entry);
	}
	m_nodes.erase(std::find(m_nodes.begin(), m_nodes.end(), l_node));
	delete l_node;
	m_dirty = true;
}

Node* NodeGraph::getNode(int p_ID) const
{
	const auto l_entry = m_allocatedIDs.find(p_ID);
	return l_entry == m_allocatedIDs.end() ? nullptr : l_entry->second;
}

Node* NodeGraph::getSourceNode(int p_inputID) const
{
	for (const std::pair<int, int>& l_link : m_links)
	{
		if (l_link.second == p_inputID)
		{
			return getNode(l_link.first);
		}
	}
	return nullptr;
}

bool NodeGraph::addLink(int p_outputID, int p_inputID)
{
	const auto l_hasPin = [](const std::vector<int>& p_pins, int p_ID) {
		return std::find(p_pins.begin(), p_pins.end(), p_ID) != p_pins.end();
	};
	Node* l_from = getNode(p_outputID);
	Node* l_to = getNode(p_inputID);
	if (!l_from || !l_to || l_from == l_to || !l_hasPin(l_from->m_outputIDs, p_outputID) || !l_hasPin(l_to->m_inputIDs, p_inputID))
	{
		return false;
	}
	// Objects can only go into the final node, and nothing else can.
	if (l_from->checkIfObject() != l_to->checkIfFinal())
	{
		return false;
	}

	// The final node takes any number of objects. Everywhere else a new wire takes the place of the old one.
	if (!l_to->checkIfFinal())
	{
		m_links.erase(std::remove_if(m_links.begin(), m_links.end(), [&](const std::pair<int, int>& p_link) {
			return p_link.second == p_inputID;
		}), m_links.end());
	}
	else if (std::find(m_links.begin(), m_links.end(), std::make_pair(p_outputID, p_inputID)) != m_links.end())
	{
		return true;
	}
	m_links.push_back(std::make_pair(p_outputID, p_inputID));
	m_dirty = true;
	return true;
}

void NodeGraph::deleteLink(int p_index)
{
	// Objects stay connected to the final node.
	if (p_index < 0 || p_index >= (int)m_links.size() || getNode(m_links[p_index].second)->checkIfFinal())
	{
		return;
	}
	m_links.erase(m_links.begin() + p_index);
	m_dirty = true;
}

void NodeGraph::arrangeNodes()
{
	// Column 0 is the final node. Every other node goes left of everything it is wired into.
	// The number of rounds is limited because the wires might go around in a circle.
	std::map<Node*, int> l_columns;
	for (size_t i = 0; i < m_nodes.size(); i++)
	{
		for (const std::pair<int, int>& l_link : m_links)
		{
			int& l_column = l_columns[getNode(l_link.first)];
			l_column = std::min(std::max(l_column, l_columns[getNode(l_link.second)] + 1), (int)m_nodes.size());
		}
	}

	// Walking back from the final node gives an order in which few wires cross.
	std::vector<Node*> l_ordered;
	const std::function<void(Node*)> l_visit = [&](Node* p_node) {
		if (!p_node || std::find(l_ordered.begin(), l_ordered.end(), p_node) != l_ordered.end())
		{
			return;
		}
		l_ordered.push_back(p_node);
		for (int l_inputID : p_node->m_inputIDs)
		{
			for (const std::pair<int, int>& l_link : m_links)
			{
				if (l_link.second == l_inputID)
				{
					l_visit(getNode(l_link.first));
				}
			}
		}
	};
	l_visit(m_finalNode);
	for (Node* l_node : m_nodes)
	{
		l_visit(l_node);
	}

	int l_lastColumn = 0;
	for (const auto& l_column : l_columns)
	{
		l_lastColumn = std::max(l_lastColumn, l_column.second);
	}
	std::map<int, float> l_columnHeights;
	for (Node* l_node : l_ordered)
	{
		const int l_column = l_columns[l_node];
		float& l_height = l_columnHeights[l_column];
		l_node->m_position = ImVec2(20.0f + 190.0f * (l_lastColumn - l_column), 20.0f + l_height);
		l_node->m_needsPlacing = true;
		// Roughly how tall the node is going to be.
		l_height += 75.0f + 20.0f * (l_node->m_inputPins.size() + l_node->m_outputPins.size())
			+ 45.0f * l_node->m_floats.size() + 115.0f * l_node->m_float3s.size() + (l_node->checkIfObject() ? 25.0f : 0.0f);
	}
}

void NodeGraph::addMaterial(Material* p_material)
{
	int l_ID = 0;
	while (std::any_of(m_materials.begin(), m_materials.end(), [&](Material* p_other) { return p_other->getID() == l_ID; }))
	{
		l_ID++;
	}
	addMaterial(p_material, l_ID);
}

void NodeGraph::addMaterial(Material* p_material, int p_ID)
{
	p_material->setID(p_ID);
	m_materials.push_back(p_material);
}

void NodeGraph::deleteMaterial(int p_ID)
{
	const auto l_material = std::find_if(m_materials.begin(), m_materials.end(), [&](Material* p_other) { return p_other->getID() == p_ID; });
	if (l_material == m_materials.end() || m_materials.size() == 1)
	{
		return;
	}
	delete *l_material;
	m_materials.erase(l_material);

	for (Node* l_node : m_nodes)
	{
		if (l_node->checkIfObject() && ((ObjectNode*)l_node)->getMaterialID() == p_ID)
		{
			((ObjectNode*)l_node)->setMaterialID(m_materials[0]->getID());
			m_dirty = true;
		}
	}
}

Material* NodeGraph::getMaterial(int p_ID) const
{
	for (Material* l_material : m_materials)
	{
		if (l_material->getID() == p_ID)
		{
			return l_material;
		}
	}
	return m_materials[0];
}

std::string NodeGraph::addCustomNode(const std::string& p_code)
{
	const custom::Header l_header = custom::parseHeader(p_code);
	if (!l_header.isValidNode())
	{
		return "";
	}
	m_customNodes[l_header.name] = p_code;
	m_dirty = true;
	return l_header.name;
}

std::string NodeGraph::addCustomMaterial(const std::string& p_code)
{
	const custom::Header l_header = custom::parseHeader(p_code);
	if (!l_header.isValidMaterial())
	{
		return "";
	}
	m_customMaterials[l_header.name] = p_code;
	m_dirty = true;
	return l_header.name;
}

void NodeGraph::recompileNodeGraph()
{
	m_dirty = false;
	ShaderGenerator::getSingleton()->generateAndSetShader();
}

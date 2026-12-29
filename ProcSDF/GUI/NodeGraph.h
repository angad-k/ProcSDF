#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "GUI/Nodes/Node.h"
class Material;

class NodeGraph
{
private:
	static NodeGraph* s_nodeGraph;

	// Which node a node ID or pin ID belongs to.
	std::map <int, Node*> m_allocatedIDs;
	std::vector<Material*> m_materials;
	bool m_dirty = false;

	int allocateID(Node* p_node);
public:
	Node* m_finalNode = nullptr;
	std::vector <Node*> m_nodes;
	// Pairs of the output pin and the input pin that a wire connects.
	std::vector<std::pair<int, int>> m_links;

	// The code of the custom nodes and materials, by the names that it gives them.
	std::map <std::string, std::string> m_customNodes;
	std::map <std::string, std::string> m_customMaterials;

	NodeGraph() = default;
	NodeGraph(const NodeGraph&) = delete;
	NodeGraph& operator=(const NodeGraph&) = delete;
	~NodeGraph();

	static NodeGraph* getSingleton() {
		if (!s_nodeGraph)
		{
			s_nodeGraph = new NodeGraph();
		}
		return s_nodeGraph;
	}
	// Deletes the current graph and carries on with this one.
	static void replaceSingleton(NodeGraph* p_nodeGraph);

	// Fills an empty graph with a sphere.
	void initialize();

	// Adds a node with new IDs, or with the ones that a project file has for it.
	void addNode(Node* p_node);
	void addNode(Node* p_node, int p_ID, const std::vector<int>& p_inputIDs, const std::vector<int>& p_outputIDs);
	void deleteNode(int p_ID);
	// The node that a node ID or pin ID belongs to, or nullptr.
	Node* getNode(int p_ID) const;
	// The node on the other end of the wire into an input pin, or nullptr.
	Node* getSourceNode(int p_inputID) const;
	// False when these two pins can't be connected.
	bool addLink(int p_outputID, int p_inputID);
	void deleteLink(int p_index);
	// Places the nodes in columns, from the shapes on the left to the final node on the right.
	void arrangeNodes();

	void addMaterial(Material* p_material);
	void addMaterial(Material* p_material, int p_ID);
	void deleteMaterial(int p_ID);
	const std::vector<Material*>& getMaterials() const
	{
		return m_materials;
	}
	// Falls back to the first material when there is none with this ID.
	Material* getMaterial(int p_ID) const;

	// Makes a custom node or material available and returns its name. Empty when the code doesn't start with the
	// comments that describe it.
	std::string addCustomNode(const std::string& p_code);
	std::string addCustomMaterial(const std::string& p_code);

	bool isDirty() const
	{
		return m_dirty;
	}
	void informModification()
	{
		m_dirty = true;
	}
	void recompileNodeGraph();
};

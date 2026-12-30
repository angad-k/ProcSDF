#pragma once
#include <string>
#include <unordered_set>
#include <vector>
#include "ImGUI/imgui.h"
#include "Scene/NodeType.h"
struct Node;

// What people do with nodes. These take care of the wires that a beginner wouldn't think of, so that there is always
// something to see: a shape gets an object, and the object stays at the end of what it shows.
// Everything goes by the IDs of nodes, because undo makes all nodes again.
namespace NodeActions
{
	// Adds a node and returns its ID. If something is selected, a shape goes into its free input and anything else goes
	// right behind it. Operations combine everything that is selected. Otherwise the node goes to the position, and a
	// shape also gets a place beside the others in the scene.
	int add(const NodeTypePointer& p_type, const std::vector<int>& p_selection, const ImVec2& p_position);
	// Adds a node at the end of a wire that comes out of a node, or at the start of one that goes into an input.
	int addBehind(const NodeTypePointer& p_type, int p_from, const ImVec2& p_position);
	int addBefore(const NodeTypePointer& p_type, int p_to, int p_input, const ImVec2& p_position);
	// Adds a node into the middle of the wire that goes into an input.
	int addBetween(const NodeTypePointer& p_type, int p_to, int p_input);

	// Whether a node can go into the middle of a wire, because nothing is wired to it yet.
	bool canInsert(int p_ID);
	void insert(int p_ID, int p_to, int p_input);
	void connect(int p_from, int p_to, int p_input);
	// Puts the end of a wire somewhere else.
	void moveWire(int p_oldTo, int p_oldInput, int p_to, int p_input);
	// The first input without a wire, or -1.
	int findFreeInput(const Node& p_node);

	// What was wired into a deleted node goes into the one behind it instead.
	void remove(const std::vector<int>& p_IDs);
	// These return the IDs of the new nodes. Copies go beside what is in the picture already.
	std::vector<int> duplicate(const std::vector<int>& p_IDs);
	std::vector<int> paste(const std::string& p_text, const ImVec2& p_middle);
	void arrange(const std::vector<int>& p_IDs);

	// Adds a matte material in a color that isn't there yet, and returns its ID.
	int addMaterial();

	// The nodes that make a difference to the picture.
	std::unordered_set<int> findShown();
	// Gives a node an object, so that it can be seen. Returns the ID of the object.
	int show(int p_ID);
}

#pragma once
#include <memory>
#include <string>
#include <vector>
#include "Common/parameter.h"

enum class NodeKind
{
	SHAPE, // knows how far away it is from every point in space
	OPERATION, // makes one shape out of others
	TRANSFORM, // moves, turns or bends the shape that goes in
	OBJECT // gives a shape a material and puts it into the scene. Nothing comes out of it.
};

// All there is to know about a sort of node.
// The shader has a function with the same name, which gets the parameters in this order. See operations.fs,
// transforms.fs and shapes.fs for what else goes in.
struct NodeType
{
	// In files and in the shader, so it has to stay the same.
	std::string m_name;
	// What people read.
	std::string m_label;
	NodeKind m_kind = NodeKind::SHAPE;
	// The heading that it is under in menus.
	std::string m_group;
	std::string m_description;
	// What its inputs are called.
	std::vector<std::string> m_inputs;
	std::vector<Parameter> m_parameters;
	// More words that people may look for.
	std::string m_keywords;
	// Whether a transform also changes the distance that comes back, and whether there are several places where it may have
	// to look for the shape. See transforms.fs for what that means for its function.
	bool m_changesDistance = false;
	bool m_hasPlaces = false;
	// Whether its function is code that people wrote themselves. That may want its parameters as other types.
	bool m_isCustom = false;
	std::vector<std::string> m_argumentTypes;
	// Whether the function only knows a flat shape. The last parameter is its depth then.
	bool m_isFlat = false;
	// Whether nodes have a text. Their function then gets its place in the TextAtlas before the parameters.
	bool m_hasText = false;
};

typedef std::shared_ptr<const NodeType> NodeTypePointer;

// The ones that come with the app, in the order of the menus.
const std::vector<NodeTypePointer>& getNodeTypes();
// nullptr when the app doesn't come with one that has this name.
NodeTypePointer findNodeType(const std::string& p_name);
// Finds out what someone's own code is for. nullptr when it doesn't make a node.
NodeTypePointer makeCustomNodeType(const std::string& p_code);

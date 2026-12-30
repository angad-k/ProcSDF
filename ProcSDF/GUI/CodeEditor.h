#pragma once
#include <vector>
#include "Scene/Material.h"
#include "Scene/NodeType.h"

// Where people write their own nodes and materials. While it is open, it is in the place of the nodes.
namespace CodeEditor
{
	// What the menu offers to people who want to write something. These aren't in any scene.
	const std::vector<NodeTypePointer>& getTemplates();
	bool isTemplate(const NodeTypePointer& p_type);
	// These give the scene new code to start with, and return what it makes.
	NodeTypePointer startNode(const NodeTypePointer& p_template);
	MaterialTypePointer startMaterial();

	// Opens the code of a node or material.
	void openNode(int p_ID);
	void openMaterial(int p_ID);
	bool isOpen();
	void close();
	// Closes it without a last look at the scene, for when that is another one now.
	void reset();

	// Fills the space that is available, unless it is closed. Returns whether it is open.
	bool draw();
}

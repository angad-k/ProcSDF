#pragma once
#include <vector>
#include "ImGUI/imgui.h"
#include "Scene/NodeType.h"

class NodeEditor
{
private:
	static NodeEditor* s_nodeEditor;

	ImVec2 m_canvasSize = ImVec2(800.0f, 600.0f);
	// Nodes that have to be put where the scene says that they are.
	bool m_mustPlaceNodes = true;

	void drawToolbar();
	void drawStatus();
	// A place in view for a new node, where it doesn't cover another one completely.
	ImVec2 findFreeSpot() const;
public:
	static NodeEditor* getSingleton() {
		if (!s_nodeEditor)
		{
			s_nodeEditor = new NodeEditor();
		}
		return s_nodeEditor;
	}

	// Adds a node somewhere in view.
	void addNode(const NodeTypePointer& p_type);
	// The IDs of the nodes that are selected.
	std::vector<int> getSelection() const;
	void deleteSelection();
	// Forgets what is selected and scrolls back to the start, for when another project gets opened.
	void reset();

	void draw();
};

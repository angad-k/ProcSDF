#pragma once
#include <string>
#include <vector>
#include "ImGUI/imgui.h"

class NodeEditor
{
private:
	static NodeEditor* s_nodeEditor;
	std::vector<int> m_selectedNodes;
	std::vector<int> m_selectedLinks;
	ImVec2 m_canvasSize = ImVec2(800.0f, 600.0f);

	void drawToolbar();
	void drawStatus();
	void drawQuitButton();
	void deleteSelection();
public:
	static NodeEditor* getSingleton() {
		if (!s_nodeEditor)
		{
			s_nodeEditor = new NodeEditor();
		}
		return s_nodeEditor;
	}

	// A place in view for a new node, where it doesn't cover another one completely.
	ImVec2 findFreeSpot() const;
	// Forgets what is selected and scrolls back to the start, for when another project gets opened.
	void reset();

	void draw();
};

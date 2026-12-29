#pragma once
#include <string>
#include <utility>
#include <vector>
class Node;

class Inspector
{
private:
	static Inspector* s_inspector;

	enum class Tab
	{
		WORLD_SETTINGS,
		RENDERING_SETTINGS,
		NODEGRAPH_SETTINGS,
		MATERIAL_SETTINGS,
	};

	Tab m_openedTab = Tab::WORLD_SETTINGS;

	int m_renderSize[2] = { 600, 400 };

	void addNode(Node* p_node);
	// Buttons with what is on them, and the name of the node that they add.
	void drawNodeButtons(const char* p_group, int p_color, const std::vector<std::pair<const char*, std::string>>& p_buttons);

	void drawWorldSettings();
	void drawRenderingSettings();
	void drawNodeGraphSettings();
	void drawMaterialSettings();
public:
	static Inspector* getSingleton() {
		if (!s_inspector)
		{
			s_inspector = new Inspector();
		}
		return s_inspector;
	}

	void draw();

	// Makes the custom node or material in a file available.
	static void addCustomNode(const std::string& p_fileName, const std::string& p_code);
	static void addCustomMaterial(const std::string& p_fileName, const std::string& p_code);
};

#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "Scene/Material.h"
struct Node;
struct SettingGroup;

// The panel for whatever is selected: a node, several of them, or the scene when nothing is.
class Inspector
{
private:
	static Inspector* s_inspector;

	// What the panel was about in the last frame.
	std::vector<int> m_lastSelection;
	// Which sections people opened or closed.
	std::unordered_map<std::string, bool> m_isOpen;

	void drawScene();
	bool drawSection(const std::string& p_key, const char* p_icon, const std::string& p_label, bool p_isOpenAtFirst);
	void drawSettings(SettingGroup& p_group, const SettingGroup& p_defaults);
	void drawNode(Node& p_node);
	void drawSeveral(const std::vector<int>& p_IDs);
	void drawActions();
	void drawMaterialPicker(const std::vector<Node*>& p_objects);
	void drawMaterial(Node& p_object);
public:
	static Inspector* getSingleton() {
		if (!s_inspector)
		{
			s_inspector = new Inspector();
		}
		return s_inspector;
	}

	// Fills the space that is available.
	void draw();

	// Adds the node or material in a GLSL file. Says so when there is none.
	static void openCode(const std::string& p_fileName, const std::string& p_code);
};

#pragma once
#include <json/json.h>
#include <string>
#include "Rendering/Renderer.h"
class NodeGraph;

// Turns the scene into the text of a .procsdf file and back.
class ProjectSaver {
private:
	// Where the camera was and what the scene was like when the project was opened or saved.
	static Camera s_savedCamera;
	static std::string s_savedScene;
	static void rememberScene();
	static std::string describeScene();

	static void saveSettings(Json::Value& p_project);
	static void saveNodeGraph(Json::Value& p_nodeGraph);
	static void saveMaterials(Json::Value& p_materials);

	static Json::Value parse(const std::string& p_text);
	// These throw a std::exception when something doesn't make sense.
	static RenderSettings loadSettings(const Json::Value& p_project, int p_version);
	static void loadNodeGraph(const Json::Value& p_saved, NodeGraph& p_nodeGraph);
	static void loadMaterials(const Json::Value& p_saved, NodeGraph& p_nodeGraph, int p_version);
public:
	// Compact text is harder to read but better for links.
	static std::string save(bool p_isCompact = false);
	// Opens a scene. If there is something wrong with it, it says so and keeps the current one.
	static bool load(const std::string& p_text);
	// Whether the scene comes with GLSL that someone wrote.
	static bool hasCustomCode(const std::string& p_text);

	static void newProject();
	static void saveProject();
	static void openProject();

	// Whether the scene is different than when it was opened or saved. Moving nodes or the camera doesn't count.
	static bool hasUnsavedChanges();
	static const Camera& getSavedCamera()
	{
		return s_savedCamera;
	}
};

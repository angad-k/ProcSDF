#pragma once
#include <json/json.h>
#include <string>
#include "Rendering/Camera.h"
class Scene;

// Turns the scene into the text of a .procsdf file and back.
//
// Version 3 of the format: only what is different from a new node, material or scene gets saved, by the keys of the
// parameters. So a key has to keep its meaning, and a default can only change together with the version.
//   { "version": 3, "loop": 6, "camera": { "origin": [x, y, z], "yaw", "pitch", "distance" },
//     "settings": { "<group>": { "<key>": value } },
//     "nodes": [{ "id": 0, "type": "Sphere", "at": [x, y], "inputs": [ID or null], "material": ID, "values": { "<key>": value } }],
//     "materials": [{ "id": 0, "type": "Diffuse", "name": "Matte 1", "values": { "<key>": value } }],
//     "customNodes": ["GLSL"], "customMaterials": ["GLSL"] }
// Nodes and materials with "custom": true have a type from the last two lists.
// A value is a number, or a list of three for a vector or a color. A number that moves is an object instead:
//   { "value": 1, "motion": "swing", "from": 0, "to": 1, "repeats": 1, "offset": 0 }
class ProjectSaver {
private:
	// Where the camera was and what the scene was like when the project was opened or saved.
	static Camera s_savedCamera;
	static std::string s_savedScene;
	static void rememberScene();
public:
	static const int CURRENT_VERSION = 3;

	// Compact text is harder to read but better for links.
	static std::string save(bool p_isCompact = false);
	// Opens a scene. If there is something wrong with it, it says so and keeps the current one.
	static bool load(const std::string& p_text);
	// Whether the scene comes with GLSL that someone wrote.
	static bool hasCustomCode(const std::string& p_text);

	// The same as JSON, for undo and for copying. The camera isn't part of these.
	static Json::Value toJson(const Scene& p_scene);
	// Throws a std::exception when something doesn't make sense. The caller owns the scene.
	static Scene* fromJson(const Json::Value& p_project);
	static std::string write(const Json::Value& p_project, bool p_isCompact);
	// Reads the text of any version. Throws a std::exception when it isn't a project.
	static Json::Value parse(const std::string& p_text);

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

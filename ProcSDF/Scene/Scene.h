#pragma once
#include <map>
#include <string>
#include <vector>
#include "Rendering/Camera.h"
#include "Scene/Material.h"
#include "Scene/Node.h"
#include "Scene/Settings.h"

// Everything that is open: nodes, materials, settings and where the camera is.
// Whoever changes something that the shader depends on through the members below has to call markChanged. That is
// everything but the values of parameters, the positions of nodes and the camera.
class Scene
{
private:
	static Scene* s_scene;

	std::map<int, Node*> m_nodesByID;
	bool m_hasChanged = true;
public:
	// The scene owns these. Add and delete them with the functions below.
	std::vector<Node*> m_nodes;
	std::vector<Material*> m_materials;
	// The code of the custom nodes and materials, by the names that it gives them.
	std::map<std::string, std::string> m_customNodes;
	std::map<std::string, std::string> m_customMaterials;
	std::vector<SettingGroup> m_settings = getDefaultSettings();
	Camera m_camera;

	Scene() = default;
	Scene(const Scene&) = delete;
	Scene& operator=(const Scene&) = delete;
	~Scene();

	// The one that is open.
	static Scene* getSingleton() {
		if (!s_scene)
		{
			s_scene = new Scene();
		}
		return s_scene;
	}
	// Deletes the one that is open and carries on with this one.
	static void replaceSingleton(Scene* p_scene);

	// Uses the first free ID, or the given one. Throws a std::exception when that is taken.
	Node* addNode(const NodeTypePointer& p_type);
	Node* addNode(const NodeTypePointer& p_type, int p_ID);
	void deleteNode(int p_ID);
	// nullptr when there is none with this ID.
	Node* getNode(int p_ID) const;

	// Whether what comes out of a node can go into an input of another. Not when it would go around in a circle.
	bool canConnect(const Node* p_from, const Node* p_to, int p_input) const;
	// Takes the place of the wire that was there. False when these can't be connected.
	bool connect(Node* p_from, Node* p_to, int p_input);
	void disconnect(Node* p_to, int p_input);
	// Places the nodes in columns, from the shapes on the left to the objects on the right.
	void arrangeNodes();
	// Only some of them, with the top left corner at 0, 0.
	void arrangeNodes(const std::vector<Node*>& p_nodes);

	Material* addMaterial(const MaterialTypePointer& p_type);
	Material* addMaterial(const MaterialTypePointer& p_type, int p_ID);
	// The last one stays. Objects that had the deleted one get the first one.
	void deleteMaterial(int p_ID);
	// Falls back to the first one when there is none with this ID.
	Material* getMaterial(int p_ID) const;

	// Makes a custom node or material available. nullptr when nobody can tell what the code is for.
	// Everything that uses one with the same name gets the new code.
	NodeTypePointer addCustomNode(const std::string& p_code);
	MaterialTypePointer addCustomMaterial(const std::string& p_code);
	// Changes the code of the one with this name, and its name if the function has another one now. Returns what is
	// wrong with the code, or an empty string.
	std::string changeCustomNode(const std::string& p_name, const std::string& p_code);
	std::string changeCustomMaterial(const std::string& p_name, const std::string& p_code);

	Parameter& getSetting(const std::string& p_group, const std::string& p_key);
	// The first number of a setting, as it is right now.
	float getSettingNumber(const std::string& p_group, const std::string& p_key) const;

	// Whether something moves by itself.
	bool hasMotion() const;
	// Whether something follows the music.
	bool hasMusic() const;

	// The shader is made again in the next frame.
	void markChanged()
	{
		m_hasChanged = true;
	}
	// Whether something changed since the last call.
	bool takeChange();
};

#pragma once
#include <array>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "Scene/Extent.h"
#include "Common/parameter.h"
struct Material;
struct Node;

// What is wrong with a shader, in words that people can read.
struct ShaderProblem
{
	std::string m_message;
	// The custom node or material whose code is wrong and the line there, or empty and 0.
	std::string m_name;
	bool m_isMaterial = false;
	int m_line = 0;

	std::string getText() const
	{
		return m_name.empty() ? m_message : m_name + ", line " + std::to_string(m_line) + ": " + m_message;
	}
};

// Turns the scene into the fragment shader that draws it.
class ShaderGenerator
{
private:
	static ShaderGenerator* s_shaderGenerator;

	std::string m_shader;
	// All of the shader but the part that draws a picture.
	std::string m_sceneCode;
	std::string m_warning;

	// Whether something comes out of a node.
	std::map<const Node*, bool> m_isDrawable;
	std::set<const Node*> m_usedNodes;
	// How much the shader can do for each of them. See getEffort.
	std::map<const Node*, Effort> m_efforts;
	// How many shapes the shader goes through for each of them, counted again for every wire.
	std::map<const Node*, int> m_weights;
	// The ones where rays still go in the same direction as outside, and where distances only matter for how far a ray can go.
	std::set<const Node*> m_straightNodes;
	// The ones that look at a box first.
	std::set<const Node*> m_boxNodes;
	std::set<int> m_incompleteNodes;
	std::string m_nodeFunctions;
	// The objects that have something to draw. The shader counts them from 1, in this order.
	std::vector<const Node*> m_objects;
	// Their nodes might not exist anymore, but these are still right.
	std::vector<int> m_objectIDs;
	// The custom nodes and materials whose code is in the shader. The shader compiler knows them by number, from 1.
	struct CustomCode
	{
		std::string m_name;
		bool m_isMaterial;
	};
	std::vector<CustomCode> m_customCode;
	// Whether the shader knows how to draw haze.
	bool m_hasHaze = false;

	void measureEfforts();
	int countPlaces(const Node* p_node) const;
	void findStraightNodes();
	bool isVaried(const Node* p_node) const;
	bool isMove(const Node* p_node) const;
	static bool needsHaze();
	int getWeight(const Node* p_node) const;
	bool isWorthBox(const Node* p_node) const;
	static bool hasText(const Node* p_node);
	bool generateNodeFunction(const Node* p_node, const std::string& p_functionName);
	std::string generateInput(size_t p_input, const Node* p_source, const std::vector<const Node*>& p_transforms);
	std::string generateLookups(const Node* p_node, const std::string& p_input);
	std::string generateRounds(const Effort& p_places, const std::string& p_code) const;
	std::string generateCall(const Node* p_node, std::string p_arguments, bool p_isFirstPlace = false);

	std::string generateUniformDeclarations();
	std::string generateConstants();
	std::string generateCustomCode();
	std::string generateMaterialCall(const Material* p_material, const std::string& p_function, const std::string& p_arguments);
	std::string generatePatternCall(const Node* p_object, const Material* p_material);
	std::string generateWindowsCall(const Node* p_object, const Material* p_material);
	std::string generateLookup(const std::string& p_signature, const std::string& p_result, const std::vector<std::string>& p_answers, const std::string& p_question = "object_index");
	std::string generateObjectLookups();
public:
	static ShaderGenerator* getSingleton() {
		if (!s_shaderGenerator)
		{
			s_shaderGenerator = new ShaderGenerator();
		}
		return s_shaderGenerator;
	}

	// Makes any text usable as a name in a shader.
	static std::string toIdentifier(const std::string& p_text);
	// The boxes around what is wired into a node right now. The shader leaves out what is in a box that is too far away.
	static std::vector<Uniform> getBoxUniforms(const Node* p_node);

	// Makes the shader for the current scene. It mostly depends on what is connected to what and hardly on the values of
	// parameters, so it often comes out the same as before.
	void generate();
	// Whether a value has changed so that the shader can't do enough for a node anymore and has to be made again.
	bool isOutdated() const;
	const std::string& getShader() const
	{
		return m_shader;
	}
	// A shader that does something else with the scene. It can call everything that comes before footer.fs.
	std::string makeShader(const std::string& p_main) const
	{
		return m_sceneCode + p_main;
	}

	// What is missing in the scene, or empty.
	const std::string& getWarning() const
	{
		return m_warning;
	}
	// The ID of the node that an object in the shader comes from, or -1 if it has no object with that number.
	int getObjectNode(int p_number) const
	{
		return p_number >= 1 && p_number <= (int)m_objectIDs.size() ? m_objectIDs[p_number - 1] : -1;
	}
	// Whether a node can't do its work because nothing is wired into one of its inputs.
	bool isIncomplete(int p_nodeID) const
	{
		return m_incompleteNodes.count(p_nodeID) > 0;
	}

	// Makes something readable out of what the shader compiler says.
	ShaderProblem explainShaderLog(const std::string& p_log) const;
};

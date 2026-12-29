#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "Common/parameter.h"
class Node;
class ObjectNode;

// Turns the node graph into the fragment shader that draws it.
class ShaderGenerator
{
private:
	static ShaderGenerator* s_shaderGenerator;

	std::string m_shader;
	bool m_shaderModified = false;
	std::string m_error;
	std::string m_warning;

	enum class NodeState { BUSY, DRAWABLE, EMPTY };
	std::map<const Node*, NodeState> m_nodeStates;
	std::set<const Node*> m_usedNodes;
	std::string m_nodeFunctions;
	// The objects that have something to draw. The shader counts them from 1, in this order.
	std::vector<ObjectNode*> m_objects;
	// The custom nodes and materials whose code is in the shader. The shader compiler knows them by number, from 1.
	std::vector<std::string> m_customNames;

	bool generateNodeFunction(Node* p_node, const std::string& p_functionName);
	Node* followWire(int p_inputID, std::vector<Node*>& p_transforms);
	std::string generateInput(size_t p_input, const Node* p_source, const std::vector<Node*>& p_transforms);
	std::string generateTransform(size_t p_input, const Node* p_transform);
	std::string generateCall(const Node* p_node, std::string p_arguments);

	std::string generateUniformDeclarations();
	std::string generateCustomCode();
	std::string generateScatterCall(const ObjectNode* p_object);
	std::string generateLookup(const std::string& p_functionTemplate, const std::string& p_caseTemplate, const std::vector<std::string>& p_answers);
	std::string generateObjectLookups();
public:
	bool m_print_shader = false;

	static ShaderGenerator* getSingleton() {
		if (!s_shaderGenerator)
		{
			s_shaderGenerator = new ShaderGenerator();
		}
		return s_shaderGenerator;
	}

	// Makes any text usable as a name in a shader.
	static std::string toIdentifier(const std::string& p_text);

	const std::string& getShader() const
	{
		return m_shader;
	}
	bool isShaderModified() const
	{
		return m_shaderModified;
	}
	void setShaderModificationHandled()
	{
		m_shaderModified = false;
	}

	// What is wrong with the graph. After an error there is no new shader, after a warning there is.
	const std::string& getError() const
	{
		return m_error;
	}
	const std::string& getWarning() const
	{
		return m_warning;
	}

	void generateAndSetShader();
	// Makes something readable out of what the shader compiler says.
	std::string explainShaderLog(const std::string& p_log) const;
};

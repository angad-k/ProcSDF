#include "Rendering/ShaderGenerator.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include "Common/constant.h"
#include "GUI/NodeGraph.h"
#include "GUI/Nodes/ObjectNode.h"
#include "GUI/Nodes/TransformNodes.h"
#include "Rendering/Materials/CustomMaterial.h"

// Puts the values in place of the $ signs, from left to right.
static std::string fill(const std::string& p_template, const std::vector<std::string>& p_values)
{
	std::string l_result;
	size_t l_next = 0;
	for (char l_character : p_template)
	{
		if (l_character == '$')
		{
			l_result += p_values.at(l_next++);
		}
		else
		{
			l_result += l_character;
		}
	}
	return l_result;
}

std::string ShaderGenerator::toIdentifier(const std::string& p_text)
{
	std::string l_identifier;
	for (char l_character : p_text)
	{
		if (std::isalnum((unsigned char)l_character))
		{
			l_identifier += l_character;
		}
		// Two underscores in a row are reserved in GLSL.
		else if (l_identifier.empty() || l_identifier.back() != '_')
		{
			l_identifier += '_';
		}
	}
	return l_identifier;
}

void ShaderGenerator::generateAndSetShader()
{
	m_error.clear();
	m_warning.clear();
	m_nodeStates.clear();
	m_usedNodes.clear();
	m_nodeFunctions.clear();
	m_objects.clear();
	m_customNames.clear();

	for (Node* l_node : NodeGraph::getSingleton()->m_nodes)
	{
		if (l_node->checkIfObject() && generateNodeFunction(l_node, "object_" + std::to_string(m_objects.size() + 1)))
		{
			m_objects.push_back((ObjectNode*)l_node);
		}
	}
	if (!m_error.empty())
	{
		return;
	}

	const std::string l_shaderHeader =
	#include "Rendering/Shaders/header.fs"
	"";

	const std::string l_shaderPrimitive =
	#include "Rendering/Shaders/primitive.fs"
	"";

	const std::string l_shaderFooter =
	#include "Rendering/Shaders/footer.fs"
	"";

	const std::string l_shader = shader_generation::VERSION
		+ l_shaderHeader
		+ generateUniformDeclarations()
		+ l_shaderPrimitive
		+ generateCustomCode()
		+ m_nodeFunctions
		+ generateObjectLookups()
		+ l_shaderFooter;

	if (m_print_shader)
	{
		std::cout << l_shader << std::endl;
	}

	// Values reach the shader through uniforms, so there is often nothing new to compile.
	if (l_shader != m_shader)
	{
		m_shader = l_shader;
		m_shaderModified = true;
	}
}

// Writes the function for the distance to what a node makes, after the functions which that one needs.
// Returns false when nothing comes out of the node. Then there is no function either.
bool ShaderGenerator::generateNodeFunction(Node* p_node, const std::string& p_functionName)
{
	const auto l_known = m_nodeStates.find(p_node);
	if (l_known != m_nodeStates.end())
	{
		if (l_known->second == NodeState::BUSY)
		{
			m_error = "The wires go around in a circle at " + p_node->getVariableName() + ".";
		}
		return l_known->second == NodeState::DRAWABLE;
	}
	m_nodeStates[p_node] = NodeState::BUSY;

	std::string l_body;
	std::vector<std::string> l_distances;
	for (size_t i = 0; i < p_node->m_inputIDs.size(); i++)
	{
		std::vector<Node*> l_transforms;
		Node* l_source = followWire(p_node->m_inputIDs[i], l_transforms);
		if (l_source && generateNodeFunction(l_source, "f_" + l_source->getVariableName()))
		{
			l_body += generateInput(i, l_source, l_transforms);
			l_distances.push_back("distance_" + std::to_string(i));
		}
	}

	std::string l_result;
	if (l_distances.size() < p_node->m_inputIDs.size())
	{
		if (m_warning.empty())
		{
			m_warning = p_node->getVariableName() + (p_node->checkIfObject() ? " isn't drawn, nothing is connected to it." : " is missing an input.");
		}
		// Show the inputs that are there while someone is still busy connecting them.
		if (!l_distances.empty())
		{
			l_result = l_distances[0];
		}
	}
	else if (p_node->checkIfObject())
	{
		l_result = l_distances[0];
	}
	else
	{
		std::string l_arguments;
		for (const std::string& l_distance : l_distances)
		{
			l_arguments += (l_arguments.empty() ? "" : ", ") + l_distance;
		}
		if (p_node->checkIfPrimitive())
		{
			l_arguments += (l_arguments.empty() ? "" : ", ") + std::string("position");
		}
		l_result = generateCall(p_node, l_arguments);
	}

	if (l_result.empty())
	{
		m_nodeStates[p_node] = NodeState::EMPTY;
		return false;
	}
	m_nodeFunctions += fill(shader_generation::object_function::FUNCTION_TEMPLATE,
		{ p_functionName, l_body + fill(shader_generation::object_function::RETURN, { l_result }) });
	m_nodeStates[p_node] = NodeState::DRAWABLE;
	return true;
}

// Follows a wire back from an input to the shape or operation that it comes from, or nullptr when there is none.
// Collects the transforms on the way, starting with the last one that gets applied to the shape.
Node* ShaderGenerator::followWire(int p_inputID, std::vector<Node*>& p_transforms)
{
	const NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	Node* l_node = l_nodeGraph->getSourceNode(p_inputID);
	while (l_node && l_node->checkIfTransform())
	{
		if (std::find(p_transforms.begin(), p_transforms.end(), l_node) != p_transforms.end())
		{
			m_error = "The wires go around in a circle at " + l_node->getVariableName() + ".";
			return nullptr;
		}
		p_transforms.push_back(l_node);
		l_node = l_nodeGraph->getSourceNode(l_node->m_inputIDs[0]);
	}
	return l_node;
}

std::string ShaderGenerator::generateInput(size_t p_input, const Node* p_source, const std::vector<Node*>& p_transforms)
{
	namespace templates = shader_generation::object_function;
	const std::string l_index = std::to_string(p_input);
	const std::string l_function = "f_" + p_source->getVariableName();

	const bool l_isScaled = std::any_of(p_transforms.begin(), p_transforms.end(), [](const Node* p_transform) {
		return dynamic_cast<const ScaleNode*>(p_transform) != nullptr;
	});
	std::string l_code = fill(templates::INPUT_POSITION, { l_index });
	if (l_isScaled)
	{
		l_code += fill(templates::INPUT_SCALE, { l_index });
	}
	for (const Node* l_transform : p_transforms)
	{
		l_code += generateTransform(p_input, l_transform);
	}
	return l_code + (l_isScaled
		? fill(templates::INPUT_DISTANCE_SCALED, { l_index, l_function, l_index, l_index })
		: fill(templates::INPUT_DISTANCE, { l_index, l_function, l_index }));
}

std::string ShaderGenerator::generateTransform(size_t p_input, const Node* p_transform)
{
	namespace templates = shader_generation::object_function;
	const std::string l_index = std::to_string(p_input);
	const TransformNode* l_builtIn = dynamic_cast<const TransformNode*>(p_transform);
	if (!l_builtIn)
	{
		return fill(templates::CUSTOM_TRANSFORM, { l_index, generateCall(p_transform, "position_" + l_index) });
	}

	m_usedNodes.insert(p_transform);
	const std::string l_uniform = p_transform->getUniforms()[0].m_name;
	switch (l_builtIn->m_TransformationType)
	{
	case TransformationType::TRANSLATION:
		return fill(templates::TRANSLATION, { l_index, l_uniform });
	case TransformationType::ROTATION_X:
		return fill(templates::ROTATION, { l_index, "x", l_index, l_uniform });
	case TransformationType::ROTATION_Y:
		return fill(templates::ROTATION, { l_index, "y", l_index, l_uniform });
	case TransformationType::ROTATION_Z:
		return fill(templates::ROTATION, { l_index, "z", l_index, l_uniform });
	case TransformationType::SCALE:
		return fill(templates::SCALING, { l_index, l_uniform, l_index, l_uniform });
	}
	return "";
}

// The call of the function that a node is named after: what goes in first, then its parameters.
std::string ShaderGenerator::generateCall(const Node* p_node, std::string p_arguments)
{
	m_usedNodes.insert(p_node);
	for (const Float3Parameter& l_float3 : p_node->m_float3s)
	{
		const std::string l_uniform = p_node->getUniformName(l_float3.m_label);
		p_arguments += ", " + l_uniform + ".x, " + l_uniform + ".y, " + l_uniform + ".z";
	}
	for (const FloatParameter& l_float : p_node->m_floats)
	{
		p_arguments += ", " + p_node->getUniformName(l_float.m_label);
	}
	return p_node->m_nodeName + "(" + p_arguments + ")";
}

std::string ShaderGenerator::generateUniformDeclarations()
{
	std::vector<Uniform> l_uniforms;
	for (const Node* l_node : NodeGraph::getSingleton()->m_nodes)
	{
		if (m_usedNodes.count(l_node))
		{
			const std::vector<Uniform> l_nodeUniforms = l_node->getUniforms();
			l_uniforms.insert(l_uniforms.end(), l_nodeUniforms.begin(), l_nodeUniforms.end());
		}
	}
	for (const Material* l_material : NodeGraph::getSingleton()->getMaterials())
	{
		const std::vector<Uniform> l_materialUniforms = l_material->getUniforms();
		l_uniforms.insert(l_uniforms.end(), l_materialUniforms.begin(), l_materialUniforms.end());
	}

	std::string l_declarations = "\n";
	for (const Uniform& l_uniform : l_uniforms)
	{
		const std::string& l_template = l_uniform.m_size == 1 ? shader_generation::uniform::UNIFORM_FLOAT
			: l_uniform.m_size == 2 ? shader_generation::uniform::UNIFORM_VEC2
			: shader_generation::uniform::UNIFORM_VEC3;
		l_declarations += fill(l_template, { l_uniform.m_name });
	}
	return l_declarations;
}

// The code of the custom nodes and materials that are in use, so that a broken one only matters once it is.
std::string ShaderGenerator::generateCustomCode()
{
	const NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	std::string l_code;
	const auto l_append = [&](const std::string& p_name, const std::string& p_code) {
		m_customNames.push_back(p_name);
		l_code += "\n#line 1 " + std::to_string(m_customNames.size()) + "\n" + p_code + "\n#line 1 0\n";
	};

	for (const auto& l_custom : l_nodeGraph->m_customNodes)
	{
		if (std::any_of(m_usedNodes.begin(), m_usedNodes.end(), [&](const Node* p_node) {
			return p_node->checkIfCustom() && p_node->m_nodeName == l_custom.first;
		}))
		{
			l_append(l_custom.first, l_custom.second);
		}
	}
	for (const auto& l_custom : l_nodeGraph->m_customMaterials)
	{
		if (std::any_of(m_objects.begin(), m_objects.end(), [&](const ObjectNode* p_object) {
			const CustomMaterial* l_material = dynamic_cast<const CustomMaterial*>(l_nodeGraph->getMaterial(p_object->getMaterialID()));
			return l_material && l_material->getCustomName() == l_custom.first;
		}))
		{
			l_append(l_custom.first, l_custom.second);
		}
	}
	return l_code;
}

std::string ShaderGenerator::generateScatterCall(const ObjectNode* p_object)
{
	namespace calls = shader_generation::scatter_calls;
	const Material* l_material = NodeGraph::getSingleton()->getMaterial(p_object->getMaterialID());
	if (l_material->m_materialType == material_type::METAL)
	{
		return fill(calls::METTALIC, { l_material->getArguments(false) });
	}
	if (l_material->m_materialType == material_type::DIELECTRIC)
	{
		return fill(calls::DIELECTRIC, { l_material->getArguments(false) });
	}
	if (l_material->m_materialType == material_type::CUSTOM)
	{
		return fill(calls::CUSTOM, { ((const CustomMaterial*)l_material)->getCustomName(), l_material->getArguments(true) });
	}
	return l_material->m_materialType == material_type::LIGHT ? calls::LIGHT : calls::DIFFUSE;
}

// A function that finds the answer for an object, given the answers for all of them in order.
std::string ShaderGenerator::generateLookup(const std::string& p_functionTemplate, const std::string& p_caseTemplate, const std::vector<std::string>& p_answers)
{
	// Compilers copy all the code behind an answer to every place that has it, and a material is a lot of code.
	// So objects with the same answer share a case, which makes big scenes compile a lot faster.
	std::map<std::string, std::string> l_labels;
	for (size_t i = 0; i < p_answers.size(); i++)
	{
		l_labels[p_answers[i]] += fill(shader_generation::CASE_LABEL, { std::to_string(i + 1) });
	}
	std::string l_cases;
	for (const auto& l_label : l_labels)
	{
		l_cases += l_label.second + fill(p_caseTemplate, { l_label.first });
	}
	// Some compilers don't accept a switch without any cases, which is what an empty scene would have.
	return fill(p_functionTemplate, { l_cases.empty() ? "" : fill(shader_generation::SWITCH_STATEMENT, { l_cases }) });
}

// The functions that look something up for an object: its color, its material and how far away it is.
std::string ShaderGenerator::generateObjectLookups()
{
	std::vector<std::string> l_colors, l_lights, l_distances, l_scatters;
	std::string l_comparisons;
	for (size_t i = 0; i < m_objects.size(); i++)
	{
		const std::string l_index = std::to_string(i + 1);
		const Material* l_material = NodeGraph::getSingleton()->getMaterial(m_objects[i]->getMaterialID());
		const bool l_isLight = l_material->m_materialType == material_type::LIGHT;
		const std::string l_color = l_material->getColorName() + (l_isLight ? "*" + l_material->getArguments(false) : "");

		l_colors.push_back(l_color);
		l_lights.push_back(l_isLight ? "true" : "false");
		l_distances.push_back("object_" + l_index + "(position)");
		l_scatters.push_back(generateScatterCall(m_objects[i]));
		l_comparisons += fill(shader_generation::closest_object_info::OBJECT_COMPARISON, { l_index, l_index });
	}
	return generateLookup(shader_generation::get_color::FUNCTION_TEMPLATE, shader_generation::get_color::CASE_STATEMENT, l_colors)
		+ generateLookup(shader_generation::is_light::FUNCTION_TEMPLATE, shader_generation::is_light::CASE_STATEMENT, l_lights)
		+ generateLookup(shader_generation::get_distance_from::FUNCTION_TEMPLATE, shader_generation::get_distance_from::CASE_STATEMENT, l_distances)
		+ fill(shader_generation::closest_object_info::FUNCTION_TEMPLATE, { l_comparisons })
		+ generateLookup(shader_generation::target_ray::FUNCTION_TEMPLATE, shader_generation::target_ray::CASE_STATEMENT, l_scatters);
}

std::string ShaderGenerator::explainShaderLog(const std::string& p_log) const
{
	std::istringstream l_lines(p_log);
	std::string l_line;
	while (std::getline(l_lines, l_line))
	{
		// Browsers write "ERROR: 1:23: ...", Nvidia "1(23) : error ..." and Mesa "1:23(4): error: ...",
		// where 1 is the number that we gave the custom code and 23 the line in it.
		const size_t l_start = l_line.find_first_of("0123456789");
		if (l_start == std::string::npos || l_line.find("arning") != std::string::npos || l_line.find("WARNING") != std::string::npos)
		{
			continue;
		}
		char* l_rest = nullptr;
		const unsigned long l_custom = std::strtoul(l_line.c_str() + l_start, &l_rest, 10);
		if (*l_rest != ':' && *l_rest != '(')
		{
			continue;
		}
		const unsigned long l_lineNumber = std::strtoul(l_rest + 1, &l_rest, 10);
		std::string l_message = l_rest;
		const size_t l_colon = l_message.find(": ");
		if (l_colon != std::string::npos)
		{
			l_message = l_message.substr(l_colon + 2);
		}

		if (l_custom >= 1 && l_custom <= m_customNames.size())
		{
			return m_customNames[l_custom - 1] + ", line " + std::to_string(l_lineNumber) + ": " + l_message;
		}
		return "Couldn't compile the scene: " + l_message;
	}
	return "The graphics driver couldn't compile the scene.";
}

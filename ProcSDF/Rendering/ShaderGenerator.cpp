#include "Rendering/ShaderGenerator.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include "Common/gl.h"
#include "Scene/Scene.h"

static const std::string SHADER_HEADER =
#include "Rendering/Shaders/header.fs"
"";
static const std::string SHADER_SHAPES =
#include "Rendering/Shaders/shapes.fs"
"";
static const std::string SHADER_OPERATIONS =
#include "Rendering/Shaders/operations.fs"
"";
static const std::string SHADER_TRANSFORMS =
#include "Rendering/Shaders/transforms.fs"
"";
static const std::string SHADER_FOOTER =
#include "Rendering/Shaders/footer.fs"
"";

ShaderGenerator* ShaderGenerator::s_shaderGenerator = nullptr;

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

void ShaderGenerator::generate()
{
	m_warning.clear();
	m_isDrawable.clear();
	m_usedNodes.clear();
	m_incompleteNodes.clear();
	m_nodeFunctions.clear();
	m_objects.clear();
	m_customNames.clear();

	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (l_node->is(NodeKind::OBJECT) && generateNodeFunction(l_node, "object_" + std::to_string(m_objects.size() + 1)))
		{
			m_objects.push_back(l_node);
		}
	}

	m_sceneCode = GLSL_VERSION
		+ generateUniformDeclarations()
		+ SHADER_HEADER
		+ SHADER_SHAPES
		+ SHADER_OPERATIONS
		+ SHADER_TRANSFORMS
		+ generateCustomCode()
		+ m_nodeFunctions
		+ generateObjectLookups();
	m_shader = makeShader(SHADER_FOOTER);
}

// Writes the function for the distance to what a node makes, after the functions which that one needs.
// Returns false when nothing comes out of the node. Then there is no function either.
bool ShaderGenerator::generateNodeFunction(const Node* p_node, const std::string& p_functionName)
{
	const auto l_known = m_isDrawable.find(p_node);
	if (l_known != m_isDrawable.end())
	{
		return l_known->second;
	}

	std::string l_body;
	std::vector<std::string> l_distances;
	for (size_t i = 0; i < p_node->m_inputs.size(); i++)
	{
		// Follow the wire back to the shape or operation that it comes from. Transforms on the way only change where
		// that gets looked up, starting with the last one that gets applied to it.
		std::vector<const Node*> l_transforms;
		const Node* l_source = p_node->m_inputs[i];
		while (l_source && l_source->is(NodeKind::TRANSFORM) && l_source->m_type->m_lookups == 0)
		{
			l_transforms.push_back(l_source);
			if (!l_source->m_inputs[0])
			{
				m_incompleteNodes.insert(l_source->m_ID);
			}
			l_source = l_source->m_inputs[0];
		}
		if (l_source && generateNodeFunction(l_source, "f_" + l_source->getVariableName()))
		{
			l_body += generateInput(i, l_source, l_transforms);
			l_distances.push_back("distance_" + std::to_string(i));
		}
	}

	std::string l_result;
	if (l_distances.size() < p_node->m_inputs.size())
	{
		m_incompleteNodes.insert(p_node->m_ID);
		if (m_warning.empty())
		{
			m_warning = p_node->is(NodeKind::OBJECT) ? "An object isn't drawn, because no shape is connected to it."
				: p_node->m_type->m_label + " needs something in every input.";
		}
		// Show the inputs that are there while someone is still busy connecting them.
		if (!l_distances.empty())
		{
			l_result = l_distances[0];
		}
	}
	else if (p_node->is(NodeKind::OBJECT))
	{
		l_result = l_distances[0];
	}
	else if (p_node->m_type->m_lookups > 0)
	{
		l_body = generateLookups(p_node, l_body);
		l_result = "closest";
	}
	else
	{
		std::string l_arguments;
		for (const std::string& l_distance : l_distances)
		{
			l_arguments += (l_arguments.empty() ? "" : ", ") + l_distance;
		}
		if (p_node->is(NodeKind::SHAPE))
		{
			l_arguments += (l_arguments.empty() ? "" : ", ") + std::string("position");
		}
		l_result = generateCall(p_node, l_arguments);
	}

	m_isDrawable[p_node] = !l_result.empty();
	if (l_result.empty())
	{
		return false;
	}
	m_nodeFunctions += "\nfloat " + p_functionName + "(vec3 position)\n{\n" + l_body + "return " + l_result + ";\n}\n";
	return true;
}

// Gets the distance to what is wired into an input, as distance_0 for the first one.
std::string ShaderGenerator::generateInput(size_t p_input, const Node* p_source, const std::vector<const Node*>& p_transforms)
{
	const std::string l_index = std::to_string(p_input);
	const std::string l_position = "position_" + l_index;
	std::string l_code = "vec3 " + l_position + " = position;\n";
	for (const Node* l_transform : p_transforms)
	{
		l_code += l_position + " = " + generateCall(l_transform, l_position) + ";\n";
	}
	return l_code + "float distance_" + l_index + " = f_" + p_source->getVariableName() + "(" + l_position + ");\n";
}

// Some transforms do more than to move the position. They look for the shape in one place after the other and keep the
// shortest distance. See transforms.fs.
std::string ShaderGenerator::generateLookups(const Node* p_node, const std::string& p_input)
{
	m_usedNodes.insert(p_node);
	const int l_lookups = p_node->m_type->m_lookups;
	const std::string l_name = "u_" + p_node->getVariableName();
	std::string l_arguments = l_lookups > 1 ? "start, next" : "position";
	for (const Uniform& l_uniform : p_node->getUniforms())
	{
		l_arguments += ", " + l_uniform.m_name;
	}
	const std::string l_lookup = "shape_lookup lookup = " + p_node->m_type->m_name + "(" + l_arguments + ");\n";
	if (l_lookups == 1)
	{
		return l_lookup + "position = lookup.position;\n" + p_input + "float closest = get_lookup_distance(lookup, distance_0);\n";
	}
	// It doesn't look up the shape where its box is too far away already.
	return "vec3 start = position;\nvec3 next = vec3(0.0);\nfloat closest = 1e20;\n"
		// Compilers write out all the rounds of a loop if they can tell how many there are, and u_sample is never below 0.
		"for(int i = min(u_sample, 0); i < " + std::to_string(l_lookups) + "; i++)\n{\n" + l_lookup
		+ "bool is_close = get_lookup_distance(lookup, Box(lookup.position - " + l_name + "_center, 2.0*" + l_name + "_reach)) < closest;\n"
		"if(is_close)\n{\nposition = lookup.position;\n" + p_input + "closest = min(closest, get_lookup_distance(lookup, distance_0));\n}\n"
		"if(!go_to_next_place(next, " + l_name + "_places, is_close)) break;\n}\n";
}

// The call of the function that a type of node is named after: what goes in first, then its parameters.
std::string ShaderGenerator::generateCall(const Node* p_node, std::string p_arguments)
{
	m_usedNodes.insert(p_node);
	for (const Parameter& l_parameter : p_node->m_parameters)
	{
		const std::string l_uniform = p_node->getUniformName(l_parameter);
		// Custom nodes have always got their vectors as three separate numbers.
		p_arguments += ", " + (p_node->m_type->m_isCustom && l_parameter.m_type == Parameter::Type::VECTOR
			? l_uniform + ".x, " + l_uniform + ".y, " + l_uniform + ".z" : l_uniform);
	}
	return p_node->m_type->m_name + "(" + p_arguments + ")";
}

std::string ShaderGenerator::generateUniformDeclarations()
{
	std::vector<Uniform> l_uniforms;
	const auto l_append = [&](const std::vector<Uniform>& p_uniforms) {
		l_uniforms.insert(l_uniforms.end(), p_uniforms.begin(), p_uniforms.end());
	};
	const Scene* l_scene = Scene::getSingleton();
	for (const SettingGroup& l_group : l_scene->m_settings)
	{
		l_append(l_group.getUniforms());
	}
	for (const Node* l_node : l_scene->m_nodes)
	{
		if (m_usedNodes.count(l_node))
		{
			l_append(l_node->getUniforms());
		}
	}
	for (const Material* l_material : l_scene->m_materials)
	{
		l_append(l_material->getUniforms());
	}

	std::string l_declarations;
	for (const Uniform& l_uniform : l_uniforms)
	{
		l_declarations += (l_uniform.m_size == 1 ? "uniform float " : l_uniform.m_size == 2 ? "uniform vec2 " : "uniform vec3 ") + l_uniform.m_name + ";\n";
	}
	return l_declarations;
}

// The code of the custom nodes and materials that are in use, so that a broken one only matters once it is.
std::string ShaderGenerator::generateCustomCode()
{
	const Scene* l_scene = Scene::getSingleton();
	std::string l_code;
	const auto l_append = [&](const std::string& p_name, const std::string& p_code) {
		m_customNames.push_back(p_name);
		l_code += "\n#line 1 " + std::to_string(m_customNames.size()) + "\n" + p_code + "\n#line 1 0\n";
	};

	for (const auto& l_custom : l_scene->m_customNodes)
	{
		if (std::any_of(m_usedNodes.begin(), m_usedNodes.end(), [&](const Node* p_node) {
			return p_node->m_type->m_isCustom && p_node->m_type->m_name == l_custom.first;
		}))
		{
			l_append(l_custom.first, l_custom.second);
		}
	}
	for (const auto& l_custom : l_scene->m_customMaterials)
	{
		if (std::any_of(m_objects.begin(), m_objects.end(), [&](const Node* p_object) {
			const Material* l_material = l_scene->getMaterial(p_object->m_materialID);
			return l_material->is(MaterialKind::CUSTOM) && l_material->m_type->m_name == l_custom.first;
		}))
		{
			l_append(l_custom.first, l_custom.second);
		}
	}
	return l_code;
}

std::string ShaderGenerator::generateScatterCall(const Node* p_object)
{
	const Material* l_material = Scene::getSingleton()->getMaterial(p_object->m_materialID);
	std::string l_arguments;
	for (const Parameter& l_parameter : l_material->m_parameters)
	{
		// Only custom materials get the color. The others look it up.
		if (l_material->is(MaterialKind::CUSTOM) || &l_parameter != &l_material->getColor())
		{
			l_arguments += ", " + l_material->getUniformName(l_parameter);
		}
	}
	switch (l_material->m_type->m_kind)
	{
	case MaterialKind::METAL:
		return "metallic_scatter(position, normal, object_index, r_in" + l_arguments + ")";
	case MaterialKind::GLASS:
		return "dielectric_scatter(position, normal, object_index, r_in, is_front_face" + l_arguments + ")";
	case MaterialKind::CUSTOM:
		return l_material->m_type->m_name + "_scatter(position, normal, r_in, is_front_face" + l_arguments + ")";
	case MaterialKind::LIGHT:
		// Light doesn't go anywhere from here.
		return "scatter_info(vec3(0.0), true, vec3(0.0))";
	default:
		return "diffuse_scatter(position, normal, object_index)";
	}
}

// A function that finds the answer for an object, given the answers for all of them in order.
std::string ShaderGenerator::generateLookup(const std::string& p_signature, const std::string& p_result, const std::vector<std::string>& p_answers)
{
	// Compilers copy all the code behind an answer to every place that has it, and a material is a lot of code.
	// So objects with the same answer share a case, which makes big scenes compile a lot faster.
	std::map<std::string, std::string> l_labels;
	for (size_t i = 0; i < p_answers.size(); i++)
	{
		l_labels[p_answers[i]] += "case " + std::to_string(i + 1) + ":\n";
	}
	std::string l_cases;
	for (const auto& l_label : l_labels)
	{
		l_cases += l_label.second + "result = " + l_label.first + ";\nbreak;\n";
	}
	// Some compilers don't accept a switch without any cases, which is what an empty scene would have.
	return "\n" + p_signature + "\n{\n" + p_result + ";\n"
		+ (l_cases.empty() ? "" : "switch(object_index)\n{\n" + l_cases + "}\n") + "return result;\n}\n";
}

// The functions that look something up for an object: its color, its material and how far away it is.
std::string ShaderGenerator::generateObjectLookups()
{
	std::vector<std::string> l_colors, l_lights, l_distances, l_scatters;
	std::string l_comparisons;
	for (size_t i = 0; i < m_objects.size(); i++)
	{
		const std::string l_index = std::to_string(i + 1);
		const Material* l_material = Scene::getSingleton()->getMaterial(m_objects[i]->m_materialID);
		std::string l_color = l_material->getUniformName(l_material->getColor());
		if (l_material->is(MaterialKind::LIGHT))
		{
			l_color += "*" + l_material->getUniformName(l_material->m_parameters[1]);
		}
		l_colors.push_back(l_color);
		l_lights.push_back(l_material->is(MaterialKind::LIGHT) ? "true" : "false");
		l_distances.push_back("object_" + l_index + "(position)");
		l_scatters.push_back(generateScatterCall(m_objects[i]));
		l_comparisons += "dist = object_" + l_index + "(position);\nif(dist <= closest.closest_distance) closest = closest_object_info(dist, " + l_index + ");\n";
	}
	return generateLookup("vec3 get_color(int object_index)", "vec3 result = vec3(1.0, 0.0, 0.0)", l_colors)
		+ generateLookup("bool is_light(int object_index)", "bool result = false", l_lights)
		+ generateLookup("float get_distance_from(vec3 position, int object_index)", "float result = 0.0", l_distances)
		+ "\nclosest_object_info get_closest_object_info(vec3 position)\n{\nclosest_object_info closest = closest_object_info(3e+38, 1);\nfloat dist;\n"
		+ l_comparisons + "return closest;\n}\n"
		+ generateLookup("scatter_info get_target_ray(vec3 position, int object_index, vec3 normal, vec3 r_in, bool is_front_face)",
			"scatter_info result = scatter_info(vec3(0.0), true, vec3(1.0))", l_scatters);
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

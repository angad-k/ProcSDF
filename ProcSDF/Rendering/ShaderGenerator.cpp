#include "Rendering/ShaderGenerator.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include "Common/custom.h"
#include "Common/gl.h"
#include "Common/Music.h"
#include "Common/Timeline.h"
#include "Rendering/Lamp.h"
#include "Scene/Extent.h"
#include "Scene/Scene.h"

static const std::string SHADER_COLORS =
#include "Rendering/Shaders/colors.fs"
"";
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
static const std::string SHADER_CUSTOM =
#include "Rendering/Shaders/custom.fs"
"";
static const std::string SHADER_LIGHT =
#include "Rendering/Shaders/light.fs"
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
	m_weights.clear();
	m_boxNodes.clear();
	m_incompleteNodes.clear();
	m_nodeFunctions.clear();
	m_objects.clear();
	m_objectIDs.clear();
	m_customCode.clear();

	measureEfforts();
	findStraightNodes();
	const ExtentMemory l_memory;
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (l_node->is(NodeKind::OBJECT) && generateNodeFunction(l_node, "object_" + std::to_string(m_objects.size() + 1)))
		{
			m_objects.push_back(l_node);
			// Letters come from a texture, which takes longer than any other shape.
			if (isWorthBox(l_node) || hasText(l_node))
			{
				m_boxNodes.insert(l_node);
			}
			m_objectIDs.push_back(l_node->m_ID);
		}
	}

	const std::string l_customCode = generateCustomCode();
	m_sceneCode = GLSL_VERSION
		+ generateUniformDeclarations()
		+ generateConstants()
		+ SHADER_COLORS
		+ SHADER_HEADER
		+ SHADER_SHAPES
		+ SHADER_OPERATIONS
		+ SHADER_TRANSFORMS
		+ (m_customCode.empty() ? "" : SHADER_CUSTOM + l_customCode)
		+ m_nodeFunctions
		+ generateObjectLookups();
	// Most scenes have no lamps. Compiling takes noticeably longer with the code for them, even when nothing uses it.
	const auto l_lamps = std::count_if(m_objects.begin(), m_objects.end(), [](const Node* p_object) {
		return Scene::getSingleton()->getMaterial(p_object->m_materialID)->is(MaterialKind::LIGHT);
	});
	m_shader = makeShader("\n#define LIGHTS " + std::to_string(l_lamps) + "\n" + SHADER_LIGHT + SHADER_FOOTER);
}

// Finds out how much the shader has to do for the nodes, now and at every other moment of the loop.
void ShaderGenerator::measureEfforts()
{
	m_efforts.clear();
	const auto l_measure = [&] {
		const ExtentMemory l_memory;
		for (const Node* l_node : Scene::getSingleton()->m_nodes)
		{
			const Effort l_effort = getEffort(l_node);
			Effort& l_most = m_efforts[l_node];
			for (size_t i = 0; i < l_effort.size(); i++)
			{
				l_most[i] = std::max(l_most[i], l_effort[i]);
			}
		}
	};
	l_measure();
	if (Scene::getSingleton()->hasMotion())
	{
		// This is a prime, so that nothing that repeats can hide between the moments.
		const int l_moments = 97;
		for (int i = 0; i < l_moments; i++)
		{
			const OtherMoment l_moment((float)i / l_moments);
			// Nobody knows how loud the music will be, so it is silent, loud and in between.
			const PretendedMusic l_music(i % 5 / 4.0f);
			l_measure();
		}
	}
}

bool ShaderGenerator::isOutdated() const
{
	const ExtentMemory l_memory;
	const std::vector<Node*>& l_nodes = Scene::getSingleton()->m_nodes;
	return (needsHaze() && !m_hasHaze) || std::any_of(l_nodes.begin(), l_nodes.end(), [&](const Node* p_node) {
		const auto l_known = m_efforts.find(p_node);
		const Effort l_effort = getEffort(p_node);
		return l_known == m_efforts.end() || l_effort[0] > l_known->second[0] || l_effort[1] > l_known->second[1] || l_effort[2] > l_known->second[2]
			|| l_effort[3] > l_known->second[3];
	});
}

// In how many places the shader looks for the shape that goes into a transform.
int ShaderGenerator::countPlaces(const Node* p_node) const
{
	const Effort& l_effort = m_efforts.at(p_node);
	return l_effort[0] * l_effort[1] * l_effort[2];
}

void ShaderGenerator::findStraightNodes()
{
	m_straightNodes.clear();
	std::set<const Node*> l_others;
	std::vector<const Node*> l_waiting;
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (l_node->is(NodeKind::OBJECT))
		{
			m_straightNodes.insert(l_node);
			l_waiting.push_back(l_node);
		}
		else if (l_node->m_type->m_name != "Translation" && !(l_node->m_type->m_name == "Union" && m_efforts[l_node][0] == 0))
		{
			l_others.insert(l_node->m_inputs.begin(), l_node->m_inputs.end());
		}
	}
	while (!l_waiting.empty())
	{
		const Node* l_node = l_waiting.back();
		l_waiting.pop_back();
		const std::string& l_type = l_node->m_type->m_name;
		if (l_node->is(NodeKind::OBJECT) || l_type == "Translation" || l_type == "Union")
		{
			for (const Node* l_input : l_node->m_inputs)
			{
				if (l_input && (l_node->is(NodeKind::OBJECT) || !l_others.count(l_node)) && m_straightNodes.insert(l_input).second)
				{
					l_waiting.push_back(l_input);
				}
			}
		}
	}
	for (const Node* l_node : l_others)
	{
		m_straightNodes.erase(l_node);
	}
}

// Whether the copies of a Repeat aren't all the same.
bool ShaderGenerator::isVaried(const Node* p_node) const
{
	return m_efforts.at(p_node)[3] > 0;
}

// Whether all that a transform has to do is to move the position.
bool ShaderGenerator::isMove(const Node* p_node) const
{
	return p_node->is(NodeKind::TRANSFORM) && !p_node->m_type->m_changesDistance && countPlaces(p_node) == 1 && !isVaried(p_node);
}

// Whether there is haze now or at another moment of the loop.
bool ShaderGenerator::needsHaze()
{
	for (const SettingGroup& l_group : Scene::getSingleton()->m_settings)
	{
		if (l_group.m_key == "fog")
		{
			const Number& l_amount = l_group.m_parameters[0].m_numbers[0];
			return l_amount.get() > 0.0f || l_amount.isMoving();
		}
	}
	return false;
}

// Only groups with at least this many shapes get a box. Smaller ones would draw faster too, but every box takes the
// compiler of Direct3D a while.
static const int BOX_WEIGHT = 28;

int ShaderGenerator::getWeight(const Node* p_node) const
{
	while (p_node && isMove(p_node))
	{
		p_node = p_node->m_inputs[0];
	}
	const auto l_known = m_weights.find(p_node);
	return l_known == m_weights.end() ? 0 : l_known->second;
}

bool ShaderGenerator::isWorthBox(const Node* p_node) const
{
	const Extent l_box = getExtent(p_node);
	return getWeight(p_node) >= BOX_WEIGHT && !(l_box.isEndless(0) && l_box.isEndless(1) && l_box.isEndless(2));
}

bool ShaderGenerator::hasText(const Node* p_node)
{
	return p_node->m_type->m_name == "Text" || std::any_of(p_node->m_inputs.begin(), p_node->m_inputs.end(), [](const Node* p_input) {
		return p_input && hasText(p_input);
	});
}

std::vector<Uniform> ShaderGenerator::getBoxUniforms(const Node* p_node)
{
	std::vector<Uniform> l_uniforms;
	if (p_node->is(NodeKind::OBJECT) || p_node->is(NodeKind::OPERATION))
	{
		for (size_t i = 0; i < p_node->m_inputs.size(); i++)
		{
			const Extent l_box = getExtent(p_node->m_inputs[i]);
			const std::string l_name = "u_" + p_node->getVariableName() + "_box_" + std::to_string(i);
			l_uniforms.emplace_back(l_name + "_middle", l_box.getMiddle(0), l_box.getMiddle(1), l_box.getMiddle(2));
			l_uniforms.emplace_back(l_name + "_size", 2.0f * l_box.getReach(0), 2.0f * l_box.getReach(1), 2.0f * l_box.getReach(2));
		}
	}
	return l_uniforms;
}

// How far away the box is around what is wired into an input.
static std::string generateBox(const Node* p_node, size_t p_input)
{
	const std::string l_name = "u_" + p_node->getVariableName() + "_box_" + std::to_string(p_input);
	return "Box(position - " + l_name + "_middle, " + l_name + "_size)";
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
	std::vector<std::string> l_distances, l_inputs;
	for (size_t i = 0; i < p_node->m_inputs.size(); i++)
	{
		// Follow the wire back to the shape or operation that it comes from. Most transforms on the way only change where
		// that gets looked up, starting with the last one that gets applied to it.
		std::vector<const Node*> l_transforms;
		const Node* l_source = p_node->m_inputs[i];
		while (l_source && isMove(l_source))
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
			l_inputs.push_back(generateInput(i, l_source, l_transforms));
			l_body += l_inputs.back();
			l_distances.push_back("distance_" + std::to_string(i));
		}
	}

	int l_weight = p_node->is(NodeKind::SHAPE) ? 1 : 0;
	for (const Node* l_input : p_node->m_inputs)
	{
		l_weight += getWeight(l_input);
	}
	m_weights[p_node] = l_weight * (p_node->m_type->m_hasPlaces ? countPlaces(p_node) : 1);
	if (p_node->is(NodeKind::OPERATION) && !p_node->m_type->m_isCustom && l_inputs.size() == 2 && p_node->m_type->m_name != "Intersection")
	{
		// It looks at the easier input first. The other one can't change the result if its box is further away than that, or
		// for a hole if it isn't as deep in the box.
		const bool l_isUnion = p_node->m_type->m_name == "Union";
		const int l_last = l_isUnion && getWeight(p_node->m_inputs[0]) > getWeight(p_node->m_inputs[1]) ? 0 : 1;
		if (isWorthBox(p_node->m_inputs[l_last]))
		{
			const std::string l_name = l_distances[l_last], l_other = l_distances[1 - l_last];
			std::string l_code = l_inputs[l_last];
			l_code.replace(l_code.rfind("float " + l_name), 6, "");
			const std::string l_blend = m_efforts[p_node][0] == 0 ? "0.0" : p_node->getUniforms()[0].m_name + ".x";
			l_body = l_inputs[1 - l_last] + "float " + l_name + " = " + generateBox(p_node, l_last) + ";\n"
				+ "if(" + l_name + " < " + (l_isUnion ? l_other + " + " + l_blend : l_blend + " - " + l_other) + ")\n{\n" + l_code + "}\n";
			m_boxNodes.insert(p_node);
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
	else if (p_node->m_type->m_changesDistance || p_node->m_type->m_hasPlaces)
	{
		l_body = generateLookups(p_node, l_body);
		l_result = "closest";
	}
	else if (p_node->is(NodeKind::OPERATION) && m_efforts[p_node][0] == 0)
	{
		// Nothing melts, and that is a lot shorter.
		const std::string& l_type = p_node->m_type->m_name;
		l_result = l_type == "Union" ? "min(distance_0, distance_1)" : l_type == "Subtraction" ? "max(distance_0, -distance_1)" : "max(distance_0, distance_1)";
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

// Some transforms do more than to move the position: they change the distance, or they look for the shape in one place
// after the other and keep the shortest distance. See transforms.fs.
std::string ShaderGenerator::generateLookups(const Node* p_node, const std::string& p_input)
{
	const Effort& l_places = m_efforts[p_node];
	const int l_count = countPlaces(p_node);
	const bool l_isVaried = isVaried(p_node), l_changesDistance = p_node->m_type->m_changesDistance || l_isVaried;
	const std::string l_start = l_count > 1 || l_isVaried ? "start" : "position";
	std::string l_code = l_changesDistance
		? "shape_lookup lookup = " + generateCall(p_node, l_start) + ";\nposition = lookup.position;\n"
		: "position = " + generateCall(p_node, l_start) + ";\n";
	l_code += p_input;
	const std::string l_distance = l_changesDistance ? "get_lookup_distance(lookup, distance_0)" : "distance_0";
	if (l_isVaried)
	{
		std::string l_uniforms;
		for (const Uniform& l_uniform : p_node->getUniforms())
		{
			l_uniforms += ", " + l_uniform.m_name;
		}
		const std::string l_others = std::string("closest = min(closest, get_way_to_others(start, ") + (m_straightNodes.count(p_node) ? "ray_direction, " : "vec3(0.0), ")
			+ (l_count == 1 ? std::string("vec3(1.0)") : "vec3(" + std::to_string(l_places[0]) + ", " + std::to_string(l_places[1]) + ", " + std::to_string(l_places[2]) + ")") + l_uniforms + "));\n";
		if (l_count == 1)
		{
			return "vec3 start = position;\n" + l_code + "float closest = " + l_distance + ";\n" + l_others;
		}
		return generateRounds(l_places, l_code + "closest = min(closest, " + l_distance + ");\n") + l_others;
	}
	if (l_count == 1)
	{
		return l_code + "float closest = " + l_distance + ";\n";
	}
	return generateRounds(l_places, l_code + "closest = min(closest, " + l_distance + ");\n");
}

// Goes through all the places that a transform has to look at.
std::string ShaderGenerator::generateRounds(const Effort& p_places, const std::string& p_code) const
{
	// Counts along x first, then along y and then along z.
	std::string l_place;
	for (int i = 0, l_step = 1; i < 3; l_step *= p_places[i++])
	{
		l_place += (i > 0 ? ", uint(i)/" : "uint(i)/") + std::to_string(l_step) + "u%" + std::to_string(p_places[i]) + "u";
	}
	return "vec3 places = vec3(" + std::to_string(p_places[0]) + ", " + std::to_string(p_places[1]) + ", " + std::to_string(p_places[2]) + ");\n"
		"vec3 start = position;\nfloat closest = 1e20;\n"
		// Compilers write out all the rounds of a loop if they can tell how many there are, and u_sample is never below 0.
		"for(int i = min(u_sample, 0); i < " + std::to_string(p_places[0] * p_places[1] * p_places[2]) + "; i++)\n{\nvec3 place = vec3(" + l_place + ");\n"
		+ p_code + "}\n";
}

// The call of the function that a type of node is named after: what goes in first, then its numbers.
std::string ShaderGenerator::generateCall(const Node* p_node, std::string p_arguments, bool p_isFirstPlace)
{
	m_usedNodes.insert(p_node);
	const NodeType& l_type = *p_node->m_type;
	if (l_type.m_hasPlaces)
	{
		p_arguments += countPlaces(p_node) == 1 || p_isFirstPlace ? ", vec3(0.0), vec3(1.0)" : ", place, places";
	}
	std::vector<std::string> l_uniforms;
	for (const Uniform& l_uniform : p_node->getUniforms())
	{
		l_uniforms.push_back(l_uniform.m_name);
	}
	const bool l_isVaried = isVaried(p_node);
	if (l_type.m_name == "Repeat" && !l_isVaried)
	{
		// The plain function only gets the center, the spacing and the last copy.
		l_uniforms.resize(3);
	}
	if (!l_type.m_isCustom)
	{
		for (const std::string& l_uniform : l_uniforms)
		{
			p_arguments += ", " + l_uniform;
		}
		return l_type.m_name + (l_isVaried ? "Varied(" : "(") + p_arguments + ")";
	}
	const std::string l_function = custom::getUniqueName(l_type.m_name, l_type.m_name, false), l_values = custom::getArguments(l_type.m_argumentTypes, l_uniforms);
	if (l_type.m_isFlat)
	{
		return "extrude(" + l_function + "(" + p_arguments + ".xy" + l_values + "), " + p_arguments + ".z, " + l_uniforms.back() + ", 0.0)";
	}
	return l_function + "(" + p_arguments + l_values + ")";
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
		if (m_boxNodes.count(l_node))
		{
			l_append(getBoxUniforms(l_node));
		}
	}
	for (const Material* l_material : l_scene->m_materials)
	{
		l_append(l_material->getUniforms());
	}
	for (const Node* l_object : m_objects)
	{
		if (l_scene->getMaterial(l_object->m_materialID)->is(MaterialKind::LIGHT))
		{
			l_append(getLampUniforms(l_object));
		}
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
	const auto l_append = [&](const std::pair<const std::string, std::string>& p_custom, bool p_isMaterial) {
		m_customCode.push_back({ p_custom.first, p_isMaterial });
		l_code += custom::prepare(p_custom.second, p_custom.first, p_isMaterial, "#line 1 " + std::to_string(m_customCode.size()));
	};

	for (const auto& l_custom : l_scene->m_customNodes)
	{
		if (std::any_of(m_usedNodes.begin(), m_usedNodes.end(), [&](const Node* p_node) {
			return p_node->m_type->m_isCustom && p_node->m_type->m_name == l_custom.first;
		}))
		{
			l_append(l_custom, false);
		}
	}
	for (const auto& l_custom : l_scene->m_customMaterials)
	{
		if (std::any_of(m_objects.begin(), m_objects.end(), [&](const Node* p_object) {
			const Material* l_material = l_scene->getMaterial(p_object->m_materialID);
			return l_material->m_type->isCode() && l_material->m_type->m_name == l_custom.first;
		}))
		{
			l_append(l_custom, true);
		}
	}
	return l_code;
}

// The kinds of materials as numbers, and which of them there are. Compilers leave out what the others would need.
std::string ShaderGenerator::generateConstants()
{
	const std::pair<const char*, MaterialKind> l_kinds[] = {
		{ "MATTE", MaterialKind::MATTE }, { "SHINY", MaterialKind::SHINY }, { "METAL", MaterialKind::METAL },
		{ "GLASS", MaterialKind::GLASS }, { "LIGHT", MaterialKind::LIGHT }, { "PATTERN", MaterialKind::PATTERN },
		{ "CUSTOM", MaterialKind::CUSTOM }, { "WINDOWS", MaterialKind::WINDOWS }, { "GLOW", MaterialKind::GLOW },
	};
	const auto l_count = [&](MaterialKind p_kind) {
		return std::count_if(m_objects.begin(), m_objects.end(), [&](const Node* p_object) {
			return Scene::getSingleton()->getMaterial(p_object->m_materialID)->is(p_kind);
		});
	};
	m_hasHaze = needsHaze();
	std::string l_code = std::string("const int GROUND = -1;\nconst bool HAS_FOG = ") + (m_hasHaze ? "true" : "false") + ";\n";
	for (const auto& l_kind : l_kinds)
	{
		// The surface below a pattern is matte or shiny.
		const bool l_isBelowPattern = (l_kind.second == MaterialKind::MATTE || l_kind.second == MaterialKind::SHINY) && l_count(MaterialKind::PATTERN) > 0;
		l_code += std::string("const int ") + l_kind.first + " = " + std::to_string((int)l_kind.second) + ";\n"
			+ "const bool HAS_" + l_kind.first + " = " + (l_count(l_kind.second) > 0 || l_isBelowPattern ? "true" : "false") + ";\n";
	}
	return l_code;
}

// A function that finds the answer for an object, given the answers for all of them in order.
std::string ShaderGenerator::generateLookup(const std::string& p_signature, const std::string& p_result, const std::vector<std::string>& p_answers, const std::string& p_question)
{
	// Objects with the same answer share a line, which makes big scenes compile faster. This isn't a switch, because the
	// compiler of Direct3D gets those wrong when there is only one case.
	std::map<std::string, std::string> l_conditions;
	for (size_t i = 0; i < p_answers.size(); i++)
	{
		if (!p_answers[i].empty())
		{
			std::string& l_condition = l_conditions[p_answers[i]];
			l_condition += (l_condition.empty() ? "" : " || ") + p_question + " == " + std::to_string(i + 1);
		}
	}
	std::string l_lines;
	for (const auto& l_condition : l_conditions)
	{
		l_lines += "if(" + l_condition.second + ") result = " + l_condition.first + ";\n";
	}
	return "\n" + p_signature + "\n{\n" + p_result + ";\n" + l_lines + "return result;\n}\n";
}

// The functions that look something up for an object: its color, its material and how far away it is.
std::string ShaderGenerator::generateObjectLookups()
{
	std::vector<std::string> l_colors, l_materials, l_patterns, l_scatters, l_lamps, l_lampObjects, l_windows;
	std::string l_comparisons, l_surroundings;
	// Puts code into an if when there is a box to look at first.
	const auto l_skip = [&](const Node* p_object, const std::string& p_closest, const std::string& p_code) {
		return !m_boxNodes.count(p_object) ? p_code : "if(" + generateBox(p_object, 0) + " < " + p_closest + ")\n{\n" + p_code + "}\n";
	};
	for (size_t i = 0; i < m_objects.size(); i++)
	{
		const std::string l_index = std::to_string(i + 1);
		const std::string l_distance = "object_" + l_index + "(position)";
		const Material* l_material = Scene::getSingleton()->getMaterial(m_objects[i]->m_materialID);
		const auto l_getUniform = [&](const std::string& p_key, const std::string& p_otherwise) {
			for (const Parameter& l_parameter : l_material->m_parameters)
			{
				if (l_parameter.m_key == p_key)
				{
					return l_material->getUniformName(l_parameter);
				}
			}
			return p_otherwise;
		};
		const bool l_isCustom = l_material->is(MaterialKind::CUSTOM), l_isPattern = l_material->is(MaterialKind::PATTERN);
		const std::string l_kind = l_isPattern ? "(" + l_getUniform("surface_shine", "0.0") + " > 0.5 ? SHINY : MATTE)" : std::to_string((int)l_material->m_type->m_kind);
		// Code doesn't have to have a color.
		const std::string l_color = l_getUniform(l_material->getColor().m_key, "vec3(1.0)");
		l_colors.push_back(l_color);
		l_materials.push_back("material_info(" + l_kind + ", " + l_color + ", " + (l_isCustom ? "0.0, 1.0, 0.0"
			: l_getUniform(l_isPattern ? "surface_roughness" : "roughness", "0.0") + ", " + (l_isPattern ? "1.0, 0.0" : l_getUniform("ior", "1.0") + ", " + l_getUniform("energy", "0.0"))) + ")");
		l_patterns.push_back(l_isPattern ? generatePatternCall(m_objects[i], l_material) : "");
		l_windows.push_back(l_material->is(MaterialKind::WINDOWS) ? generateWindowsCall(m_objects[i], l_material) : "");
		l_scatters.push_back(l_isCustom ? generateMaterialCall(l_material, l_material->m_type->m_name + "_scatter", "position, normal, r_in, is_front_face") : "");
		const std::string l_box = "u_" + m_objects[i]->getVariableName();
		l_lamps.push_back(l_material->is(MaterialKind::LIGHT)
			? "lamp_info(" + l_box + "_center, " + l_box + "_reach, " + l_box + "_fill, " + l_color + ", " + l_getUniform("energy", "0.0") + ")" : "");

		l_comparisons += "dist = " + l_distance + ";\nif(dist <= closest.closest_distance) closest = closest_object_info(dist, " + l_index + ");\n";
		if (l_material->is(MaterialKind::GLASS))
		{
			l_surroundings += l_skip(m_objects[i], "around.glass_distance", "dist = " + l_distance + ";\nif(dist < 0.0) around.medium = " + l_index + ";\ndist = abs(dist);\n"
				+ "if(dist < around.glass_distance) { around.glass_distance = dist; around.glass_index = " + l_index + "; }\n");
		}
		else
		{
			const bool l_isLamp = l_material->is(MaterialKind::LIGHT);
			if (l_isLamp)
			{
				l_lampObjects.push_back(l_index);
			}
			// Only the code of a custom material can send light into a solid object.
			l_surroundings += l_skip(m_objects[i], "around.solid_distance", "dist = " + (l_isLamp ? "mix(3e+38, " + l_distance + ", has_lamps)" : l_distance)
				+ (l_isCustom ? "*(inside == " + l_index + " ? -1.0 : 1.0)" : "") + ";\n"
				+ "if(dist < around.solid_distance) { around.solid_distance = dist; around.solid_index = " + l_index + "; }\n");
		}
	}
	return generateLookup("vec3 get_color(int object_index)", "vec3 result = vec3(1.0, 0.0, 0.0)", l_colors)
		+ generateLookup("material_info get_material(int object_index)", "material_info result = material_info(GROUND, u_ground_color, u_ground_shine, 1.0, 0.0)", l_materials)
		+ generateLookup("vec3 get_pattern(int object_index, vec3 position, vec3 color)", "vec3 result = color", l_patterns)
		+ generateLookup("windows_info get_windows(int object_index, vec3 position, vec3 normal)",
			"windows_info result = windows_info(position, normal, vec3(0.0), vec3(1.0), vec3(0.0), vec2(0.0))", l_windows)
		+ generateLookup("scatter_info get_custom_scatter(int object_index, vec3 position, vec3 normal, vec3 r_in, bool is_front_face)",
			"scatter_info result = scatter_info(vec3(0.0), false, vec3(0.0))", l_scatters)
		+ generateLookup("lamp_info get_lamp(int object_index)", "lamp_info result = lamp_info(vec3(0.0), vec3(0.0), 0.0, vec3(0.0), 0.0)", l_lamps)
		+ generateLookup("int get_lamp_object(int lamp)", "int result = 0", l_lampObjects, "lamp")
		+ "\nclosest_object_info get_closest_object_info(vec3 position)\n{\nclosest_object_info closest = closest_object_info(3e+38, 1);\nfloat dist;\n"
		+ l_comparisons + "return closest;\n}\n"
		+ "\nsurroundings_info get_surroundings(vec3 position, int inside, bool has_lamps)\n{\nsurroundings_info around = surroundings_info(3e+38, 1, 3e+38, 1, 0);\nfloat dist;\n"
		+ l_surroundings + "return around;\n}\n";
}

// The call of the function that a custom material or a pattern comes with.
std::string ShaderGenerator::generateMaterialCall(const Material* p_material, const std::string& p_function, const std::string& p_arguments)
{
	std::vector<std::string> l_uniforms;
	for (const Parameter& l_parameter : p_material->m_parameters)
	{
		l_uniforms.push_back(p_material->getUniformName(l_parameter));
	}
	return custom::getUniqueName(p_function, p_material->m_type->m_name, true) + "(" + p_arguments + custom::getArguments(p_material->m_type->m_argumentTypes, l_uniforms) + ")";
}

// A pattern moves along with its object, so this goes through the transforms right in front of it.
std::string ShaderGenerator::generatePatternCall(const Node* p_object, const Material* p_material)
{
	std::string l_position = "position";
	const Node* l_node = p_object->m_inputs[0];
	while (l_node && l_node->is(NodeKind::TRANSFORM) && !l_node->m_type->m_changesDistance && !l_node->m_type->m_hasPlaces)
	{
		l_position = generateCall(l_node, l_position);
		l_node = l_node->m_inputs[0];
	}
	return generateMaterialCall(p_material, p_material->m_type->m_name, l_position);
}

// Windows stay on a wall that is twisted or bent, so these also go through that. The normal is the way that a place a bit
// further out goes.
std::string ShaderGenerator::generateWindowsCall(const Node* p_object, const Material* p_material)
{
	std::string l_position = "position", l_outside = "position + 0.01*normal";
	const Node* l_node = p_object->m_inputs[0];
	while (l_node && l_node->is(NodeKind::TRANSFORM) && !l_node->m_type->m_isCustom && l_node->m_type->m_name != "Repeat" && l_node->m_type->m_name != "Mirror")
	{
		const std::string l_ending = l_node->m_type->m_changesDistance ? ".position" : "";
		// Of the two halves of something bent, this takes the one that is on the same side.
		l_position = generateCall(l_node, l_position, true) + l_ending;
		l_outside = generateCall(l_node, l_outside, true) + l_ending;
		l_node = l_node->m_inputs[0];
	}
	std::map<std::string, std::string> l_names;
	for (const Parameter& l_parameter : p_material->m_parameters)
	{
		l_names[l_parameter.m_key] = p_material->getUniformName(l_parameter);
	}
	return "windows_info(" + l_position + ", " + l_outside + ", " + l_names["light"] + ", vec3(" + l_names["width"] + ", " + l_names["height"] + ", " + l_names["frame"] + "), vec3("
		+ l_names["lit"] + ", " + l_names["energy"] + ", " + l_names["shift"] + "), vec2(" + l_names["seed"] + ", " + l_names["roughness"] + "))";
}

ShaderProblem ShaderGenerator::explainShaderLog(const std::string& p_log) const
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

		if (l_custom >= 1 && l_custom <= m_customCode.size())
		{
			const CustomCode& l_code = m_customCode[l_custom - 1];
			return { custom::explain(custom::withOriginalNames(l_message, l_code.m_name, l_code.m_isMaterial)), l_code.m_name, l_code.m_isMaterial, (int)l_lineNumber };
		}
		return { "Couldn't compile the scene: " + l_message };
	}
	return { "The graphics driver couldn't compile the scene." };
}

#include "Common/ProjectSaver.h"
#include <algorithm>
#include <memory>
#include <stdexcept>
#include "Common/constant.h"
#include "Common/logger.h"
#include "Common/os.h"
#include "GUI/GUI.h"
#include "GUI/NodeEditor.h"
#include "GUI/NodeGraph.h"
#include "GUI/Nodes/CustomNode.h"
#include "GUI/Nodes/NodeTypes.h"
#include "GUI/Nodes/ObjectNode.h"
#include "Rendering/Materials/CustomMaterial.h"
#include "Rendering/Materials/Dielectric.h"
#include "Rendering/Materials/Diffuse.h"
#include "Rendering/Materials/Light.h"
#include "Rendering/Materials/Metal.h"

namespace world_settings = save_project::world_settings;
namespace render_settings = save_project::render_settings;
namespace node_graph_settings = save_project::node_graph_settings;
namespace material_settings = save_project::material_settings;

// Nodes that are wired in a row take some of the stack each, and browsers don't have much of it.
static const Json::ArrayIndex NODE_LIMIT = 2000;

Camera ProjectSaver::s_savedCamera;
std::string ProjectSaver::s_savedScene;

static Json::Value toJson(const float* p_values, int p_count)
{
	Json::Value l_array(Json::arrayValue);
	for (int i = 0; i < p_count; i++)
	{
		l_array.append(p_values[i]);
	}
	return l_array;
}

static void fromJson(const Json::Value& p_array, float* p_values, int p_count)
{
	if (!p_array.isArray() || (int)p_array.size() != p_count)
	{
		throw std::runtime_error("a list has the wrong length");
	}
	for (int i = 0; i < p_count; i++)
	{
		p_values[i] = p_array[i].asFloat();
	}
}

static Json::Value saveParameters(const std::vector<FloatParameter>& p_floats)
{
	Json::Value l_array(Json::arrayValue);
	for (const FloatParameter& l_float : p_floats)
	{
		l_array.append(l_float.m_value);
	}
	return l_array;
}

static Json::Value saveParameters(const std::vector<Float3Parameter>& p_float3s)
{
	Json::Value l_array(Json::arrayValue);
	for (const Float3Parameter& l_float3 : p_float3s)
	{
		l_array.append(toJson(l_float3.m_value, 3));
	}
	return l_array;
}

static void loadParameters(const Json::Value& p_floats, const Json::Value& p_float3s,
	std::vector<FloatParameter>& p_floatParameters, std::vector<Float3Parameter>& p_float3Parameters)
{
	if (p_floats.size() != p_floatParameters.size() || p_float3s.size() != p_float3Parameters.size())
	{
		throw std::runtime_error("something has the wrong number of parameters");
	}
	for (Json::ArrayIndex i = 0; i < p_floats.size(); i++)
	{
		p_floatParameters[i].m_value = p_floats[i].asFloat();
	}
	for (Json::ArrayIndex i = 0; i < p_float3s.size(); i++)
	{
		fromJson(p_float3s[i], p_float3Parameters[i].m_value, 3);
	}
}

static std::vector<int> loadIDs(const Json::Value& p_array)
{
	std::vector<int> l_IDs;
	for (const Json::Value& l_ID : p_array)
	{
		l_IDs.push_back(l_ID.asInt());
	}
	return l_IDs;
}

std::string ProjectSaver::save(bool p_isCompact)
{
	Json::Value l_project;
	l_project[save_project::VERSION] = save_project::CURRENT_VERSION;
	saveSettings(l_project);
	saveNodeGraph(l_project[node_graph_settings::NODE_GRAPH_SETTINGS]);
	saveMaterials(l_project[material_settings::MATERIAL_SETTINGS]);

	Json::StreamWriterBuilder l_writer;
	l_writer["indentation"] = p_isCompact ? "" : "   ";
	// All that a float has. More would turn 1.6 into 1.6000000238418579.
	l_writer["precision"] = 7;
	return Json::writeString(l_writer, l_project);
}

void ProjectSaver::saveSettings(Json::Value& p_project)
{
	const RenderSettings& l_settings = Renderer::getSingleton()->m_settings;

	Json::Value& l_world = p_project[world_settings::WORLD_SETTINGS];
	l_world[world_settings::CAMERA_ORIGIN] = toJson(l_settings.m_camera.m_origin, 3);
	l_world[world_settings::CAMERA_YAW] = l_settings.m_camera.m_yaw;
	l_world[world_settings::CAMERA_PITCH] = l_settings.m_camera.m_pitch;
	l_world[world_settings::CAMERA_DISTANCE] = l_settings.m_camera.m_distance;
	l_world[world_settings::CAMERA_FOCAL_LENGTH] = l_settings.m_camera.m_focalLength;
	l_world[world_settings::TOP_COLOR] = toJson(l_settings.m_horizonTopColor, 3);
	l_world[world_settings::BOTTOM_COLOR] = toJson(l_settings.m_horizonBottomColor, 3);

	Json::Value& l_render = p_project[render_settings::RENDER_SETTINGS];
	for (int l_value : l_settings.m_values)
	{
		l_render[render_settings::RENDER_VALUES].append(l_value);
	}
	for (bool l_value : l_settings.m_debugValues)
	{
		l_render[render_settings::RENDER_DEBUG_VALUES].append(l_value);
	}
	for (const float* l_color : l_settings.m_debugColors)
	{
		l_render[render_settings::RENDER_DEBUG_COLORS].append(toJson(l_color, 3));
	}
}

RenderSettings ProjectSaver::loadSettings(const Json::Value& p_project, int p_version)
{
	RenderSettings l_settings;

	const Json::Value& l_world = p_project[world_settings::WORLD_SETTINGS];
	fromJson(l_world[world_settings::CAMERA_ORIGIN], l_settings.m_camera.m_origin, 3);
	l_settings.m_camera.m_focalLength = l_world[world_settings::CAMERA_FOCAL_LENGTH].asFloat();
	fromJson(l_world[world_settings::TOP_COLOR], l_settings.m_horizonTopColor, 3);
	fromJson(l_world[world_settings::BOTTOM_COLOR], l_settings.m_horizonBottomColor, 3);
	if (l_world.isMember(world_settings::CAMERA_DISTANCE))
	{
		l_settings.m_camera.m_yaw = l_world[world_settings::CAMERA_YAW].asFloat();
		l_settings.m_camera.m_pitch = l_world[world_settings::CAMERA_PITCH].asFloat();
		l_settings.m_camera.m_distance = l_world[world_settings::CAMERA_DISTANCE].asFloat();
	}
	else
	{
		// From before the camera could turn.
		l_settings.m_camera.aimAtCenter();
	}

	const Json::Value& l_render = p_project[render_settings::RENDER_SETTINGS];
	const Json::Value& l_values = l_render[render_settings::RENDER_VALUES];
	const Json::Value& l_debugValues = l_render[render_settings::RENDER_DEBUG_VALUES];
	const Json::Value& l_debugColors = l_render[render_settings::RENDER_DEBUG_COLORS];
	if (l_values.size() != RenderSettings::VALUE_COUNT || l_debugValues.size() != RenderSettings::DEBUG_COUNT || l_debugColors.size() != RenderSettings::DEBUG_COUNT - 1)
	{
		throw std::runtime_error("the render settings are incomplete");
	}
	for (int i = 0; i < RenderSettings::VALUE_COUNT; i++)
	{
		// Without limits a file could keep the GPU busy forever.
		l_settings.m_values[i] = std::min(std::max(l_values[i].asInt(), 1), RenderSettings::VALUE_LIMITS[i]);
	}
	if (p_version < 2)
	{
		// All samples used to be drawn at once, so files have few of them to keep it fast. Now they add up over time.
		int& l_samples = l_settings.m_values[RenderSettings::SAMPLES];
		l_samples = std::max(l_samples, RenderSettings().m_values[RenderSettings::SAMPLES]);
	}
	for (int i = 0; i < RenderSettings::DEBUG_COUNT; i++)
	{
		l_settings.m_debugValues[i] = l_debugValues[i].asBool();
		if (i > 0)
		{
			fromJson(l_debugColors[i - 1], l_settings.m_debugColors[i - 1], 3);
		}
	}
	return l_settings;
}

void ProjectSaver::saveNodeGraph(Json::Value& p_nodeGraph)
{
	const NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	for (const Node* l_node : l_nodeGraph->m_nodes)
	{
		p_nodeGraph[node_graph_settings::NODE_ID].append(l_node->m_ID);

		Json::Value& l_saved = p_nodeGraph[std::to_string(l_node->m_ID)];
		l_saved[node_graph_settings::NODE_NAME] = l_node->m_nodeName;
		l_saved[node_graph_settings::POSITION].append((int)l_node->m_position.x);
		l_saved[node_graph_settings::POSITION].append((int)l_node->m_position.y);
		for (int l_ID : l_node->m_inputIDs)
		{
			l_saved[node_graph_settings::INPUT_IDS].append(l_ID);
		}
		for (int l_ID : l_node->m_outputIDs)
		{
			l_saved[node_graph_settings::OUTPUT_IDS].append(l_ID);
		}
		if (!l_node->m_floats.empty())
		{
			l_saved[node_graph_settings::INPUT_FLOAT] = saveParameters(l_node->m_floats);
		}
		if (!l_node->m_float3s.empty())
		{
			l_saved[node_graph_settings::INPUT_FLOAT3] = saveParameters(l_node->m_float3s);
		}
		if (l_node->checkIfCustom())
		{
			const std::string l_fileName = l_node->m_nodeName + file_extension::GLSL;
			l_saved[node_graph_settings::FILE_NAME] = l_fileName;
			p_nodeGraph[node_graph_settings::CUSTOM_FILE_CONTENT][l_fileName] = l_nodeGraph->m_customNodes.at(l_node->m_nodeName);
		}
		if (l_node->checkIfObject())
		{
			l_saved[node_graph_settings::MATERIAL_ID] = std::to_string(((const ObjectNode*)l_node)->getMaterialID());
		}
	}

	p_nodeGraph[node_graph_settings::NODE_LINK] = Json::Value(Json::arrayValue);
	for (const std::pair<int, int>& l_link : l_nodeGraph->m_links)
	{
		Json::Value l_saved;
		l_saved.append(l_link.first);
		l_saved.append(l_link.second);
		p_nodeGraph[node_graph_settings::NODE_LINK].append(l_saved);
	}
}

void ProjectSaver::loadNodeGraph(const Json::Value& p_saved, NodeGraph& p_nodeGraph)
{
	if (p_saved[node_graph_settings::NODE_ID].size() > NODE_LIMIT)
	{
		throw std::runtime_error("it has more than " + std::to_string(NODE_LIMIT) + " nodes");
	}

	bool l_hasPositions = true;
	for (const Json::Value& l_ID : p_saved[node_graph_settings::NODE_ID])
	{
		const Json::Value& l_saved = p_saved[l_ID.asString()];
		const std::string l_name = l_saved[node_graph_settings::NODE_NAME].asString();

		Node* l_node = nullptr;
		if (l_saved.isMember(node_graph_settings::FILE_NAME))
		{
			const std::string l_code = p_saved[node_graph_settings::CUSTOM_FILE_CONTENT][l_saved[node_graph_settings::FILE_NAME].asString()].asString();
			if (p_nodeGraph.addCustomNode(l_code).empty())
			{
				throw std::runtime_error("the code of " + l_name + " is missing");
			}
			l_node = new CustomNode(l_code);
		}
		else
		{
			l_node = createNode(l_name);
			if (!l_node)
			{
				throw std::runtime_error("this version doesn't have the node " + l_name);
			}
		}
		p_nodeGraph.addNode(l_node, l_ID.asInt(), loadIDs(l_saved[node_graph_settings::INPUT_IDS]), loadIDs(l_saved[node_graph_settings::OUTPUT_IDS]));

		loadParameters(l_saved[node_graph_settings::INPUT_FLOAT], l_saved[node_graph_settings::INPUT_FLOAT3], l_node->m_floats, l_node->m_float3s);
		if (l_node->checkIfObject())
		{
			((ObjectNode*)l_node)->setMaterialID(std::stoi(l_saved[node_graph_settings::MATERIAL_ID].asString()));
		}
		if (l_saved.isMember(node_graph_settings::POSITION))
		{
			float l_position[2];
			fromJson(l_saved[node_graph_settings::POSITION], l_position, 2);
			l_node->m_position = ImVec2(l_position[0], l_position[1]);
		}
		else
		{
			l_hasPositions = false;
		}
	}
	if (!p_nodeGraph.m_finalNode)
	{
		throw std::runtime_error("the final node is missing");
	}

	for (const Json::Value& l_link : p_saved[node_graph_settings::NODE_LINK])
	{
		p_nodeGraph.addLink(l_link[0].asInt(), l_link[1].asInt());
	}
	if (!l_hasPositions)
	{
		p_nodeGraph.arrangeNodes();
	}
}

void ProjectSaver::saveMaterials(Json::Value& p_materials)
{
	const NodeGraph* l_nodeGraph = NodeGraph::getSingleton();
	for (const Material* l_material : l_nodeGraph->getMaterials())
	{
		p_materials[material_settings::MATERIAL_ID].append(l_material->getID());

		Json::Value& l_saved = p_materials[std::to_string(l_material->getID())];
		l_saved[material_settings::MATERIAL_TYPE] = l_material->m_materialType;
		l_saved[material_settings::NAME] = l_material->getName();
		l_saved[material_settings::COLOR] = toJson(l_material->getColor(), 3);
		if (!l_material->m_floats.empty())
		{
			l_saved[material_settings::INPUT_FLOAT] = saveParameters(l_material->m_floats);
		}
		if (!l_material->m_float3s.empty())
		{
			l_saved[material_settings::INPUT_FLOAT3] = saveParameters(l_material->m_float3s);
		}
		if (l_material->m_materialType == material_type::CUSTOM)
		{
			const std::string& l_customName = ((const CustomMaterial*)l_material)->getCustomName();
			const std::string l_fileName = l_customName + file_extension::GLSL;
			l_saved[material_settings::CUSTOM_NAME] = l_customName;
			l_saved[material_settings::FILE_NAME] = l_fileName;
			p_materials[material_settings::CUSTOM_FILE_CONTENT][l_fileName] = l_nodeGraph->m_customMaterials.at(l_customName);
		}
	}
}

void ProjectSaver::loadMaterials(const Json::Value& p_saved, NodeGraph& p_nodeGraph, int p_version)
{
	for (const Json::Value& l_ID : p_saved[material_settings::MATERIAL_ID])
	{
		const Json::Value& l_saved = p_saved[l_ID.asString()];
		const std::string l_type = l_saved[material_settings::MATERIAL_TYPE].asString();

		std::unique_ptr<Material> l_material;
		if (l_type == material_type::DIFFUSE)
		{
			l_material.reset(new Diffuse());
		}
		else if (l_type == material_type::METAL)
		{
			l_material.reset(new Metal());
		}
		else if (l_type == material_type::DIELECTRIC)
		{
			l_material.reset(new Dielectric());
		}
		else if (l_type == material_type::LIGHT)
		{
			l_material.reset(new Light());
		}
		else if (l_type == material_type::CUSTOM)
		{
			const std::string l_code = p_saved[material_settings::CUSTOM_FILE_CONTENT][l_saved[material_settings::FILE_NAME].asString()].asString();
			if (p_nodeGraph.addCustomMaterial(l_code).empty())
			{
				throw std::runtime_error("the code of a custom material is missing");
			}
			l_material.reset(new CustomMaterial(l_code));
		}
		else
		{
			throw std::runtime_error("this version doesn't have the material " + l_type);
		}

		float l_color[3];
		fromJson(l_saved[material_settings::COLOR], l_color, 3);
		l_material->setColor(l_color);
		loadParameters(l_saved[material_settings::INPUT_FLOAT], l_saved[material_settings::INPUT_FLOAT3], l_material->m_floats, l_material->m_float3s);
		if (p_version < 2 && l_type == material_type::LIGHT)
		{
			// The energy didn't do anything yet, and was usually left at 0.
			l_material->m_floats[0].m_value = 1.0f;
		}

		Material* l_added = l_material.release();
		p_nodeGraph.addMaterial(l_added, l_ID.asInt());
		if (l_saved.isMember(material_settings::NAME))
		{
			l_added->setName(l_saved[material_settings::NAME].asString());
		}
	}
	if (p_nodeGraph.getMaterials().empty())
	{
		throw std::runtime_error("there are no materials");
	}
}

Json::Value ProjectSaver::parse(const std::string& p_text)
{
	Json::Value l_project;
	std::string l_errors;
	const std::unique_ptr<Json::CharReader> l_reader(Json::CharReaderBuilder().newCharReader());
	if (!l_reader->parse(p_text.data(), p_text.data() + p_text.size(), &l_project, &l_errors) || !l_project.isObject())
	{
		throw std::runtime_error("it isn't a ProcSDF project");
	}
	return l_project;
}

bool ProjectSaver::load(const std::string& p_text)
{
	try
	{
		const Json::Value l_project = parse(p_text);
		const int l_version = l_project.get(save_project::VERSION, 1).asInt();
		const RenderSettings l_settings = loadSettings(l_project, l_version);
		std::unique_ptr<NodeGraph> l_nodeGraph(new NodeGraph());
		loadNodeGraph(l_project[node_graph_settings::NODE_GRAPH_SETTINGS], *l_nodeGraph);
		loadMaterials(l_project[material_settings::MATERIAL_SETTINGS], *l_nodeGraph, l_version);

		// Nothing can go wrong anymore, so this is the moment to let go of the current scene.
		GUI::getSingleton()->clearNotification();
		NodeGraph::replaceSingleton(l_nodeGraph.release());
		NodeEditor::getSingleton()->reset();
		Renderer::getSingleton()->startNewScene(l_settings);
		NodeGraph::getSingleton()->recompileNodeGraph();
		rememberScene();
		return true;
	}
	catch (const std::exception& l_error)
	{
		ERR(std::string("Couldn't open the project: ") + l_error.what());
		GUI::getSingleton()->notify(std::string("Couldn't open that: ") + l_error.what() + ".", true);
		return false;
	}
}

bool ProjectSaver::hasCustomCode(const std::string& p_text)
{
	try
	{
		const Json::Value l_project = parse(p_text);
		return !l_project[node_graph_settings::NODE_GRAPH_SETTINGS][node_graph_settings::CUSTOM_FILE_CONTENT].empty()
			|| !l_project[material_settings::MATERIAL_SETTINGS][material_settings::CUSTOM_FILE_CONTENT].empty();
	}
	catch (const std::exception&)
	{
		return false;
	}
}

void ProjectSaver::newProject()
{
	NodeGraph* l_nodeGraph = new NodeGraph();
	l_nodeGraph->initialize();
	NodeGraph::replaceSingleton(l_nodeGraph);
	NodeEditor::getSingleton()->reset();
	Renderer::getSingleton()->startNewScene(RenderSettings());
	NodeGraph::getSingleton()->recompileNodeGraph();
	rememberScene();
}

std::string ProjectSaver::describeScene()
{
	Json::Value l_scene;
	Json::Value& l_nodeGraph = l_scene[node_graph_settings::NODE_GRAPH_SETTINGS];
	saveNodeGraph(l_nodeGraph);
	saveMaterials(l_scene[material_settings::MATERIAL_SETTINGS]);
	for (const Node* l_node : NodeGraph::getSingleton()->m_nodes)
	{
		l_nodeGraph[std::to_string(l_node->m_ID)].removeMember(node_graph_settings::POSITION);
	}
	return Json::writeString(Json::StreamWriterBuilder(), l_scene);
}

void ProjectSaver::rememberScene()
{
	s_savedCamera = Renderer::getSingleton()->m_settings.m_camera;
	s_savedScene = describeScene();
}

bool ProjectSaver::hasUnsavedChanges()
{
	return describeScene() != s_savedScene;
}

void ProjectSaver::saveProject()
{
	if (OS::saveFile("scene" + file_extension::PROCSDF, file_extension::PROCSDF, save()))
	{
		rememberScene();
	}
}

void ProjectSaver::openProject()
{
	OS::openFile(file_extension::PROCSDF, [](const std::string&, const std::string& p_content) {
		load(p_content);
	});
}

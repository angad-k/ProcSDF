#include "Common/ProjectSaver.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include "Common/custom.h"
#include "Common/History.h"
#include "Common/logger.h"
#include "Common/Music.h"
#include "Common/OldProjects.h"
#include "Common/os.h"
#include "Common/Timeline.h"
#include "GUI/GUI.h"
#include "GUI/NodeEditor.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

// Nodes that are wired in a row take some of the stack each, and browsers don't have much of it.
static const Json::ArrayIndex NODE_LIMIT = 2000;
static const Json::ArrayIndex MATERIAL_LIMIT = 500;
static const int REPEAT_LIMIT = 32;

Camera ProjectSaver::s_savedCamera;

// Saving

static Json::Value saveNumber(const Number& p_number)
{
	if (!p_number.isMoving())
	{
		return p_number.m_value;
	}
	const Motion& l_motion = p_number.m_motion;
	Json::Value l_saved;
	l_saved["value"] = p_number.m_value;
	l_saved["motion"] = Motion::getName(l_motion.m_kind);
	l_saved["from"] = l_motion.m_from;
	l_saved["to"] = l_motion.m_to;
	if (l_motion.m_repeats != 1)
	{
		l_saved["repeats"] = l_motion.m_repeats;
	}
	if (l_motion.m_offset != 0.0f)
	{
		l_saved["offset"] = l_motion.m_offset;
	}
	return l_saved;
}

// Adds the parameters that aren't like the ones of something new.
static void saveParameters(Json::Value& p_owner, const std::string& p_key, const std::vector<Parameter>& p_parameters, const std::vector<Parameter>& p_defaults)
{
	for (size_t i = 0; i < p_parameters.size(); i++)
	{
		const Parameter& l_parameter = p_parameters[i];
		if (l_parameter.hasSameValue(p_defaults[i]))
		{
			continue;
		}
		Json::Value& l_saved = p_owner[p_key][l_parameter.m_key];
		if (l_parameter.m_numbers.size() == 1)
		{
			l_saved = saveNumber(l_parameter.m_numbers[0]);
			continue;
		}
		for (const Number& l_number : l_parameter.m_numbers)
		{
			l_saved.append(saveNumber(l_number));
		}
	}
}

Json::Value ProjectSaver::toJson(const Scene& p_scene)
{
	Json::Value l_project;
	l_project["version"] = CURRENT_VERSION;
	if (Timeline::getLength() != Timeline::DEFAULT_LENGTH)
	{
		l_project["loop"] = Timeline::getLength();
	}
	for (size_t i = 0; i < p_scene.m_settings.size(); i++)
	{
		const SettingGroup& l_group = p_scene.m_settings[i];
		Json::Value l_saved;
		saveParameters(l_saved, l_group.m_key, l_group.m_parameters, getDefaultSettings()[i].m_parameters);
		if (!l_saved.isNull())
		{
			l_project["settings"][l_group.m_key] = l_saved[l_group.m_key];
		}
	}

	l_project["nodes"] = Json::Value(Json::arrayValue);
	for (const Node* l_node : p_scene.m_nodes)
	{
		Json::Value l_saved;
		l_saved["id"] = l_node->m_ID;
		l_saved["type"] = l_node->m_type->m_name;
		if (l_node->m_type->m_isCustom)
		{
			l_saved["custom"] = true;
		}
		l_saved["at"].append((int)std::lround(l_node->m_position.x));
		l_saved["at"].append((int)std::lround(l_node->m_position.y));
		if (std::any_of(l_node->m_inputs.begin(), l_node->m_inputs.end(), [](const Node* p_input) { return p_input != nullptr; }))
		{
			for (const Node* l_input : l_node->m_inputs)
			{
				l_saved["inputs"].append(l_input ? Json::Value(l_input->m_ID) : Json::Value());
			}
		}
		if (l_node->is(NodeKind::OBJECT))
		{
			l_saved["material"] = l_node->m_materialID;
		}
		if (l_node->m_type->m_hasText)
		{
			l_saved["text"] = l_node->m_text;
		}
		saveParameters(l_saved, "values", l_node->m_parameters, l_node->m_type->m_parameters);
		l_project["nodes"].append(l_saved);
	}

	for (const Material* l_material : p_scene.m_materials)
	{
		Json::Value l_saved;
		l_saved["id"] = l_material->m_ID;
		l_saved["type"] = l_material->m_type->m_name;
		if (l_material->m_type->isCode())
		{
			l_saved["custom"] = true;
		}
		l_saved["name"] = l_material->m_name;
		saveParameters(l_saved, "values", l_material->m_parameters, l_material->m_type->m_parameters);
		l_project["materials"].append(l_saved);
	}

	// Only the code that something uses, because it is most of a link.
	for (const auto& l_custom : p_scene.m_customNodes)
	{
		if (std::any_of(p_scene.m_nodes.begin(), p_scene.m_nodes.end(), [&](const Node* p_node) {
			return p_node->m_type->m_isCustom && p_node->m_type->m_name == l_custom.first;
		}))
		{
			l_project["customNodes"].append(l_custom.second);
		}
	}
	for (const auto& l_custom : p_scene.m_customMaterials)
	{
		if (std::any_of(p_scene.m_materials.begin(), p_scene.m_materials.end(), [&](const Material* p_material) {
			return p_material->m_type->isCode() && p_material->m_type->m_name == l_custom.first;
		}))
		{
			l_project["customMaterials"].append(l_custom.second);
		}
	}
	return l_project;
}

std::string ProjectSaver::write(const Json::Value& p_project, bool p_isCompact)
{
	Json::StreamWriterBuilder l_writer;
	l_writer["indentation"] = p_isCompact ? "" : "   ";
	// All that a float has. More would turn 1.6 into 1.6000000238418579.
	l_writer["precision"] = 7;
	return Json::writeString(l_writer, p_project);
}

// Whether the nodes are where loading would put them if it didn't know any positions.
static bool isArranged(Scene& p_scene)
{
	std::vector<ImVec2> l_positions;
	for (Node* l_node : p_scene.m_nodes)
	{
		l_positions.push_back(l_node->m_position);
		l_node->m_position = ImVec2(0.0f, 0.0f);
	}
	p_scene.arrangeNodes();
	bool l_isArranged = true;
	for (size_t i = 0; i < l_positions.size(); i++)
	{
		ImVec2& l_position = p_scene.m_nodes[i]->m_position;
		l_isArranged = l_isArranged && std::lround(l_position.x) == std::lround(l_positions[i].x) && std::lround(l_position.y) == std::lround(l_positions[i].y);
		l_position = l_positions[i];
	}
	return l_isArranged;
}

std::string ProjectSaver::save(bool p_isCompact)
{
	Scene& l_scene = *Scene::getSingleton();
	Json::Value l_project = toJson(l_scene);
	if (p_isCompact && isArranged(l_scene))
	{
		for (Json::Value& l_node : l_project["nodes"])
		{
			l_node.removeMember("at");
		}
	}
	Json::Value& l_camera = l_project["camera"];
	for (float l_value : l_scene.m_camera.m_origin)
	{
		l_camera["origin"].append(l_value);
	}
	l_camera["yaw"] = l_scene.m_camera.m_yaw;
	l_camera["pitch"] = l_scene.m_camera.m_pitch;
	l_camera["distance"] = l_scene.m_camera.m_distance;
	return write(l_project, p_isCompact);
}

// Loading

static float loadFloat(const Json::Value& p_saved, float p_min = -1e9f, float p_max = 1e9f)
{
	const double l_value = p_saved.asDouble();
	return std::isnan(l_value) ? 0.0f : (float)std::min(std::max(l_value, (double)p_min), (double)p_max);
}

static void loadNumber(const Json::Value& p_saved, const Parameter& p_parameter, Number& p_number)
{
	// People have made nice things with values that the interface wouldn't allow, so only counts have to stay within
	// their limits. Otherwise a file could keep the graphics card busy forever.
	const bool l_isLimited = p_parameter.hasLimits() && p_parameter.m_type == Parameter::Type::WHOLE;
	const float l_min = l_isLimited ? p_parameter.m_min : -1e9f;
	const float l_max = l_isLimited ? p_parameter.m_max : 1e9f;
	if (!p_saved.isObject())
	{
		p_number.m_value = loadFloat(p_saved, l_min, l_max);
		return;
	}
	Motion& l_motion = p_number.m_motion;
	p_number.m_value = loadFloat(p_saved["value"], l_min, l_max);
	l_motion.m_kind = Motion::findKind(p_saved["motion"].asString());
	l_motion.m_from = loadFloat(p_saved["from"], l_min, l_max);
	l_motion.m_to = loadFloat(p_saved["to"], l_min, l_max);
	l_motion.m_repeats = std::min(std::max(p_saved.get("repeats", 1).asInt(), 1), REPEAT_LIMIT);
	l_motion.m_offset = loadFloat(p_saved["offset"], 0.0f, 1.0f);
}

static void loadParameters(const Json::Value& p_saved, std::vector<Parameter>& p_parameters)
{
	if (p_saved.isNull())
	{
		return;
	}
	for (const std::string& l_key : p_saved.getMemberNames())
	{
		const Json::Value& l_value = p_saved[l_key];
		Parameter* l_parameter = findParameter(p_parameters, l_key);
		if (!l_parameter)
		{
			// Maybe from a later version. The rest of the scene is still worth opening.
			continue;
		}
		if (l_parameter->m_numbers.size() == 1)
		{
			loadNumber(l_value, *l_parameter, l_parameter->m_numbers[0]);
			continue;
		}
		if (!l_value.isArray() || l_value.size() != l_parameter->m_numbers.size())
		{
			throw std::runtime_error("a list has the wrong length");
		}
		for (Json::ArrayIndex i = 0; i < l_value.size(); i++)
		{
			loadNumber(l_value[i], *l_parameter, l_parameter->m_numbers[i]);
		}
	}
}

// Leaves out what is over the limit, but never half of a character.
static std::string shorten(const std::string& p_text, size_t p_limit)
{
	if (p_text.size() <= p_limit)
	{
		return p_text;
	}
	size_t l_end = p_limit;
	// All bytes of a character but the first one look like this.
	while (l_end > 0 && ((unsigned char)p_text[l_end] & 0xC0) == 0x80)
	{
		l_end--;
	}
	return p_text.substr(0, l_end);
}

// Why something with own code can't be opened. Code that nobody can read also doesn't say for sure what it is called, so
// this prefers the one that mentions the name.
static std::string explainMissing(const std::string& p_name, const Json::Value& p_codes, bool p_isMaterial)
{
	const std::string l_what = (p_isMaterial ? "the material " : "the node ") + p_name;
	std::string l_problem;
	bool l_isNamed = false;
	for (const Json::Value& l_code : p_codes)
	{
		const std::string l_text = l_code.asString();
		const std::string l_found = custom::describe(l_text, p_isMaterial).m_problem;
		const bool l_hasName = l_text.find(p_name) != std::string::npos;
		if (!l_found.empty() && (l_problem.empty() || (l_hasName && !l_isNamed)))
		{
			l_problem = l_found;
			l_isNamed = l_hasName;
		}
	}
	if (l_problem.empty())
	{
		return "the code of " + l_what + " is missing";
	}
	if (l_problem.back() == '.')
	{
		// Whoever shows this adds one.
		l_problem.pop_back();
	}
	return "the code of " + l_what + " doesn't work. " + l_problem;
}

static void loadNodes(const Json::Value& p_saved, const Json::Value& p_codes, Scene& p_scene)
{
	if (p_saved.size() > NODE_LIMIT)
	{
		throw std::runtime_error("it has more than " + std::to_string(NODE_LIMIT) + " nodes");
	}
	bool l_hasPositions = true;
	for (const Json::Value& l_saved : p_saved)
	{
		const std::string l_name = l_saved["type"].asString();
		NodeTypePointer l_type;
		if (l_saved["custom"].asBool())
		{
			const auto l_code = p_scene.m_customNodes.find(l_name);
			l_type = l_code == p_scene.m_customNodes.end() ? nullptr : makeCustomNodeType(l_code->second);
		}
		else
		{
			l_type = findNodeType(l_name);
		}
		if (!l_type)
		{
			throw std::runtime_error(l_saved["custom"].asBool() ? explainMissing(l_name, p_codes, false) : "this version doesn't have the node " + l_name);
		}
		Node* l_node = p_scene.addNode(l_type, l_saved["id"].asInt());
		loadParameters(l_saved["values"], l_node->m_parameters);
		l_node->m_materialID = l_saved["material"].asInt();
		if (l_type->m_hasText)
		{
			l_node->m_text = shorten(l_saved["text"].asString(), NODE_TEXT_LIMIT);
		}
		if (l_saved.isMember("at"))
		{
			l_node->m_position = ImVec2(loadFloat(l_saved["at"][0], -1e6f, 1e6f), loadFloat(l_saved["at"][1], -1e6f, 1e6f));
		}
		else
		{
			l_hasPositions = false;
		}
	}
	for (const Json::Value& l_saved : p_saved)
	{
		Node* l_node = p_scene.getNode(l_saved["id"].asInt());
		int l_input = 0;
		for (const Json::Value& l_source : l_saved["inputs"])
		{
			// Wires that make no sense get left out.
			p_scene.connect(l_source.isNull() ? nullptr : p_scene.getNode(l_source.asInt()), l_node, l_input++);
		}
	}
	if (!l_hasPositions)
	{
		p_scene.arrangeNodes();
	}
}

static void loadMaterials(const Json::Value& p_saved, const Json::Value& p_codes, Scene& p_scene)
{
	if (p_saved.size() > MATERIAL_LIMIT)
	{
		throw std::runtime_error("it has more than " + std::to_string(MATERIAL_LIMIT) + " materials");
	}
	for (const Json::Value& l_saved : p_saved)
	{
		const std::string l_name = l_saved["type"].asString();
		MaterialTypePointer l_type;
		if (l_saved["custom"].asBool())
		{
			const auto l_code = p_scene.m_customMaterials.find(l_name);
			l_type = l_code == p_scene.m_customMaterials.end() ? nullptr : makeCustomMaterialType(l_code->second);
		}
		else
		{
			l_type = findMaterialType(l_name);
		}
		if (!l_type)
		{
			throw std::runtime_error(l_saved["custom"].asBool() ? explainMissing(l_name, p_codes, true) : "this version doesn't have the material " + l_name);
		}
		Material* l_material = p_scene.addMaterial(l_type, l_saved["id"].asInt());
		loadParameters(l_saved["values"], l_material->m_parameters);
		if (l_saved.isMember("name"))
		{
			l_material->m_name = l_saved["name"].asString();
		}
	}
	if (p_scene.m_materials.empty())
	{
		throw std::runtime_error("there are no materials");
	}
}

static void loadCamera(const Json::Value& p_saved, Camera& p_camera)
{
	if (p_saved["origin"].size() != 3)
	{
		throw std::runtime_error("nobody knows where the camera is");
	}
	for (Json::ArrayIndex i = 0; i < 3; i++)
	{
		p_camera.m_origin[i] = loadFloat(p_saved["origin"][i]);
	}
	if (p_saved.isMember("distance"))
	{
		p_camera.m_yaw = loadFloat(p_saved["yaw"], -360.0f, 360.0f);
		p_camera.m_pitch = loadFloat(p_saved["pitch"], -89.0f, 89.0f);
		p_camera.m_distance = loadFloat(p_saved["distance"], 0.05f, 1e6f);
	}
	else
	{
		// From before the camera could turn.
		p_camera.aimAtCenter();
	}
}

Scene* ProjectSaver::fromJson(const Json::Value& p_project)
{
	std::unique_ptr<Scene> l_scene(new Scene());
	for (const Json::Value& l_code : p_project["customNodes"])
	{
		l_scene->addCustomNode(l_code.asString());
	}
	for (const Json::Value& l_code : p_project["customMaterials"])
	{
		l_scene->addCustomMaterial(l_code.asString());
	}
	for (SettingGroup& l_group : l_scene->m_settings)
	{
		loadParameters(p_project["settings"][l_group.m_key], l_group.m_parameters);
	}
	loadNodes(p_project["nodes"], p_project["customNodes"], *l_scene);
	loadMaterials(p_project["materials"], p_project["customMaterials"], *l_scene);
	return l_scene.release();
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
	const int l_version = l_project.get("version", 1).asInt();
	if (l_version > CURRENT_VERSION)
	{
		throw std::runtime_error("it was made with a newer version of ProcSDF");
	}
	return l_version < 3 ? upgradeProject(l_project, l_version) : l_project;
}

bool ProjectSaver::load(const std::string& p_text)
{
	try
	{
		const Json::Value l_project = parse(p_text);
		std::unique_ptr<Scene> l_scene(fromJson(l_project));
		loadCamera(l_project["camera"], l_scene->m_camera);
		const float l_length = loadFloat(l_project.get("loop", Timeline::DEFAULT_LENGTH));

		// Nothing can go wrong anymore, so this is the moment to let go of the current scene.
		History::getSingleton()->finishChange();
		Timeline::setLength(l_length);
		openScene(l_scene.release());
		return true;
	}
	catch (const std::exception& l_error)
	{
		ERR(std::string("Couldn't open the project: ") + l_error.what());
		GUI::getSingleton()->notify(std::string("Couldn't open that: ") + l_error.what() + ".", true);
		return false;
	}
}

void ProjectSaver::openScene(Scene* p_scene)
{
	Timeline::setMoment(0.0f);
	Music::reset();
	Scene::replaceSingleton(p_scene);
	GUI::getSingleton()->clearNotification();
	NodeEditor::getSingleton()->reset();
	Renderer::getSingleton()->startNewScene();
	History::getSingleton()->addOpenedScene();
	s_savedCamera = p_scene->m_camera;
}

bool ProjectSaver::hasCustomCode(const std::string& p_text)
{
	try
	{
		const Json::Value l_project = parse(p_text);
		return !l_project["customNodes"].empty() || !l_project["customMaterials"].empty();
	}
	catch (const std::exception&)
	{
		return false;
	}
}

void ProjectSaver::newProject()
{
	Scene* l_scene = new Scene();
	l_scene->addMaterial(findMaterialType("Diffuse"));
	Node* l_sphere = l_scene->addNode(findNodeType("Sphere"));
	Node* l_object = l_scene->addNode(findNodeType("Object node"));
	l_scene->connect(l_sphere, l_object, 0);
	l_scene->arrangeNodes();

	History::getSingleton()->finishChange();
	Timeline::setLength(Timeline::DEFAULT_LENGTH);
	openScene(l_scene);
}

void ProjectSaver::saveProject()
{
	if (OS::saveFile("scene" + file_extension::PROCSDF, file_extension::PROCSDF, save()))
	{
		s_savedCamera = Scene::getSingleton()->m_camera;
	}
}

void ProjectSaver::openProject()
{
	OS::openFile(file_extension::PROCSDF, [](const std::string&, const std::string& p_content) {
		load(p_content);
	});
}

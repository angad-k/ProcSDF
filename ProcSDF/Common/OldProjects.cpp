#include "Common/OldProjects.h"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "Common/custom.h"
#include "Scene/Settings.h"

// What the parameters are called now, in the order in which old projects have them: vectors first, then numbers.
static const std::map<std::string, std::vector<std::string>> NODE_KEYS = {
	{ "Sphere", { "radius" } },
	{ "Box", { "size" } },
	{ "RoundBox", { "size", "corner" } },
	{ "BoxFrame", { "size", "thickness" } },
	{ "Cylinder", { "start", "end", "radius" } },
	{ "Capsule", { "start", "end", "radius" } },
	{ "Cone", { "sin", "cos", "height" } },
	{ "Torus", { "radius", "tube" } },
	{ "Union", {} },
	{ "Subtraction", {} },
	{ "Intersection", {} },
	{ "Round", { "radius" } },
	{ "Onion", { "thickness" } },
	{ "Translation", { "offset" } },
	{ "Rotation_X", { "angle" } },
	{ "Rotation_Y", { "angle" } },
	{ "Rotation_Z", { "angle" } },
	{ "Scale", { "factor" } },
	{ "Object node", {} },
};
static const std::map<std::string, std::vector<std::string>> MATERIAL_KEYS = {
	{ "Diffuse", {} },
	{ "Metal", { "roughness" } },
	{ "Dielectric", { "ior", "roughness" } },
	{ "Light", { "energy" } },
};

static std::vector<std::string> findKeys(const std::map<std::string, std::vector<std::string>>& p_keys, const std::string& p_name)
{
	const auto l_keys = p_keys.find(p_name);
	if (l_keys == p_keys.end())
	{
		throw std::runtime_error("nobody knows what " + p_name + " is");
	}
	return l_keys->second;
}

static std::vector<std::string> getCustomKeys(const std::string& p_code, bool p_isMaterial)
{
	std::vector<std::string> l_keys;
	for (const Parameter& l_parameter : custom::describe(p_code, p_isMaterial).m_parameters)
	{
		l_keys.push_back(l_parameter.m_key);
	}
	if (p_isMaterial && !l_keys.empty())
	{
		// The first one is the color, and that is somewhere else.
		l_keys.erase(l_keys.begin());
	}
	return l_keys;
}

static Json::Value upgradeValues(const Json::Value& p_old, const std::vector<std::string>& p_keys)
{
	const Json::Value& l_vectors = p_old["inputFloat3"];
	const Json::Value& l_numbers = p_old["inputFloat"];
	if (l_vectors.size() + l_numbers.size() != p_keys.size())
	{
		throw std::runtime_error("something has the wrong number of parameters");
	}
	Json::Value l_values(Json::objectValue);
	for (Json::ArrayIndex i = 0; i < p_keys.size(); i++)
	{
		l_values[p_keys[i]] = i < l_vectors.size() ? l_vectors[i] : l_numbers[i - l_vectors.size()];
	}
	return l_values;
}

static float getDefault(const std::string& p_group, const std::string& p_key)
{
	for (const SettingGroup& l_group : getDefaultSettings())
	{
		for (const Parameter& l_parameter : l_group.m_parameters)
		{
			if (l_group.m_key == p_group && l_parameter.m_key == p_key)
			{
				return l_parameter.m_numbers[0].m_value;
			}
		}
	}
	return 0.0f;
}

static void upgradeSettings(const Json::Value& p_old, Json::Value& p_project)
{
	const Json::Value& l_world = p_old["worldSettings"];
	Json::Value& l_camera = p_project["camera"];
	l_camera["origin"] = l_world["cameraOrigin"];
	if (l_world.isMember("cameraDistance"))
	{
		l_camera["yaw"] = l_world["cameraYaw"];
		l_camera["pitch"] = l_world["cameraPitch"];
		l_camera["distance"] = l_world["cameraDistance"];
	}

	Json::Value& l_settings = p_project["settings"];
	l_settings["sky"]["top"] = l_world["horizonTopColor"];
	l_settings["sky"]["bottom"] = l_world["horizonBottomColor"];
	l_settings["camera"]["focal"] = l_world["focalLength"];

	const Json::Value& l_render = p_old["renderSettings"];
	const Json::Value& l_values = l_render["renderValues"];
	const Json::Value& l_debug = l_render["renderDebugValues"];
	if (l_values.size() != 4 || l_debug.size() != 4)
	{
		throw std::runtime_error("the render settings are incomplete");
	}
	// Light goes other ways now and needs more of these than files have. They were also kept low to make it fast.
	const char* const l_qualityKeys[] = { "bounces", "samples", "steps", "distance" };
	for (int i = 0; i < 4; i++)
	{
		if (l_values[i].asInt() > getDefault("quality", l_qualityKeys[i]))
		{
			l_settings["quality"][l_qualityKeys[i]] = l_values[i];
		}
	}
	// The first one used to switch the others on.
	const char* const l_debugKeys[] = { "bounces", "distance", "steps" };
	for (int i = 0; i < 3; i++)
	{
		l_settings["debug"][l_debugKeys[i]] = l_debug[0].asBool() && l_debug[i + 1].asBool() ? 1 : 0;
	}
}

static Json::Value upgradeNode(const Json::Value& p_old, const Json::Value& p_customCode)
{
	const std::string l_type = p_old["nodeName"].asString();
	Json::Value l_node;
	l_node["type"] = l_type;
	if (p_old.isMember("position"))
	{
		l_node["at"] = p_old["position"];
	}
	if (p_old.isMember("fileName"))
	{
		l_node["custom"] = true;
		l_node["values"] = upgradeValues(p_old, getCustomKeys(p_customCode[p_old["fileName"].asString()].asString(), false));
		return l_node;
	}

	Json::Value& l_values = l_node["values"];
	l_values = upgradeValues(p_old, findKeys(NODE_KEYS, l_type));
	if (l_type == "Object node")
	{
		l_node["material"] = std::stoi(p_old["materialID"].asString());
	}
	else if (l_type == "Cone")
	{
		// It had the sine and cosine of the angle at the tip.
		const double l_cosine = l_values["cos"].asDouble();
		l_values["radius"] = l_cosine == 0.0 ? 0.0 : l_values["height"].asDouble() * l_values["sin"].asDouble() / l_cosine;
		l_values.removeMember("sin");
		l_values.removeMember("cos");
	}
	else if (l_type == "RoundBox" || l_type == "BoxFrame")
	{
		// They had half of the size, and the rounded edges came on top of it.
		const double l_edge = l_type == "RoundBox" ? l_values["corner"].asDouble() : 0.0;
		Json::Value l_size(Json::arrayValue);
		for (const Json::Value& l_half : l_values["size"])
		{
			l_size.append(2.0 * (l_half.asDouble() + l_edge));
		}
		l_values["size"] = l_size;
		if (l_type == "BoxFrame")
		{
			l_values["thickness"] = 2.0 * l_values["thickness"].asDouble();
		}
	}
	else if (l_type == "Onion")
	{
		// It had the thickness to each side.
		l_values["thickness"] = 2.0 * l_values["thickness"].asDouble();
	}
	return l_node;
}

static void upgradeNodes(const Json::Value& p_old, Json::Value& p_project)
{
	// Wires used to go from pin to pin, and every pin had an ID. Now they are part of the node that they lead to.
	const std::string FINAL_NODE = "Final node";
	std::map<int, int> l_sources;
	std::map<int, std::pair<int, int>> l_targets;
	std::map<int, Json::ArrayIndex> l_indices;
	const auto l_throwIfTaken = [](bool p_isNew) {
		if (!p_isNew)
		{
			throw std::runtime_error("two things in the graph have the same ID");
		}
	};

	Json::Value& l_nodes = p_project["nodes"];
	l_nodes = Json::Value(Json::arrayValue);
	for (const Json::Value& l_savedID : p_old["nodeID"])
	{
		const Json::Value& l_old = p_old[l_savedID.asString()];
		if (l_old["nodeName"].asString() == FINAL_NODE)
		{
			// Every object is part of the picture now, so there is nothing for this one to do.
			continue;
		}
		const int l_ID = l_savedID.asInt();
		for (const Json::Value& l_pin : l_old["outputIDS"])
		{
			l_throwIfTaken(l_sources.emplace(l_pin.asInt(), l_ID).second);
		}
		int l_input = 0;
		for (const Json::Value& l_pin : l_old["inputIDs"])
		{
			l_throwIfTaken(l_targets.emplace(l_pin.asInt(), std::make_pair(l_ID, l_input++)).second);
		}
		l_throwIfTaken(l_indices.emplace(l_ID, l_nodes.size()).second);
		Json::Value l_node = upgradeNode(l_old, p_old["customFileContent"]);
		l_node["id"] = l_ID;
		l_node["inputs"] = Json::Value(Json::arrayValue);
		l_nodes.append(l_node);
	}
	for (const Json::Value& l_link : p_old["nodeLink"])
	{
		const auto l_source = l_sources.find(l_link[0].asInt());
		const auto l_target = l_targets.find(l_link[1].asInt());
		if (l_source != l_sources.end() && l_target != l_targets.end())
		{
			l_nodes[l_indices[l_target->second.first]]["inputs"][l_target->second.second] = l_source->second;
		}
	}
	for (const Json::Value& l_code : p_old["customFileContent"])
	{
		p_project["customNodes"].append(l_code);
	}
}

static void upgradeMaterials(const Json::Value& p_old, int p_version, Json::Value& p_project)
{
	for (const Json::Value& l_ID : p_old["materialID"])
	{
		const Json::Value& l_old = p_old[l_ID.asString()];
		const std::string l_type = l_old["materialType"].asString();
		Json::Value l_material;
		l_material["id"] = l_ID.asInt();
		if (l_type == "Custom")
		{
			l_material["type"] = l_old["customName"];
			l_material["custom"] = true;
			l_material["values"] = upgradeValues(l_old, getCustomKeys(p_old["customFileContent"][l_old["fileName"].asString()].asString(), true));
		}
		else
		{
			l_material["type"] = l_type;
			l_material["values"] = upgradeValues(l_old, findKeys(MATERIAL_KEYS, l_type));
			if (p_version < 2 && l_type == "Light")
			{
				// The energy didn't do anything yet, and was usually left at 0.
				l_material["values"]["energy"] = 1.0;
			}
			else if (l_type == "Dielectric" && l_material["values"]["ior"].asDouble() <= 0.0)
			{
				// Light couldn't get into it, so it was a mirror.
				l_material["type"] = "Metal";
				l_material["values"].removeMember("ior");
			}
		}
		l_material["values"]["color"] = l_old["color"];
		l_material["name"] = l_old.isMember("name") ? l_old["name"] : Json::Value("Material#" + l_ID.asString());
		p_project["materials"].append(l_material);
	}
	for (const Json::Value& l_code : p_old["customFileContent"])
	{
		p_project["customMaterials"].append(l_code);
	}
}

Json::Value upgradeProject(const Json::Value& p_old, int p_version)
{
	Json::Value l_project;
	upgradeSettings(p_old, l_project);
	upgradeNodes(p_old["nodeGraphSettings"], l_project);
	upgradeMaterials(p_old["materialSettings"], p_version, l_project);
	return l_project;
}

#include "Common/Clipboard.h"
#include <algorithm>
#include <exception>
#include <map>
#include <memory>
#include <set>
#include "Common/ProjectSaver.h"
#include "Scene/Scene.h"

std::string Clipboard::copy(const std::vector<int>& p_nodeIDs)
{
	Json::Value l_project = ProjectSaver::toJson(*Scene::getSingleton());
	const std::set<int> l_wanted(p_nodeIDs.begin(), p_nodeIDs.end());
	Json::Value l_nodes(Json::arrayValue);
	for (const Json::Value& l_node : l_project["nodes"])
	{
		if (l_wanted.count(l_node["id"].asInt()))
		{
			l_nodes.append(l_node);
		}
	}
	l_project["nodes"] = l_nodes;
	l_project.removeMember("settings");
	return ProjectSaver::write(l_project, true);
}

// Finds the same material in the scene, or adds it.
static int takeOverMaterial(const Material& p_material)
{
	Scene* l_scene = Scene::getSingleton();
	for (const Material* l_known : l_scene->m_materials)
	{
		if (l_known->m_type->m_name == p_material.m_type->m_name && l_known->m_name == p_material.m_name
			&& std::equal(l_known->m_parameters.begin(), l_known->m_parameters.end(), p_material.m_parameters.begin(), p_material.m_parameters.end(),
				[](const Parameter& p_first, const Parameter& p_second) { return p_first.hasSameValue(p_second); }))
		{
			return l_known->m_ID;
		}
	}
	Material* l_material = l_scene->addMaterial(p_material.m_type);
	l_material->m_name = p_material.m_name;
	l_material->m_parameters = p_material.m_parameters;
	return l_material->m_ID;
}

std::vector<int> Clipboard::paste(const std::string& p_text, const ImVec2& p_middle)
{
	std::unique_ptr<Scene> l_copied;
	try
	{
		l_copied.reset(ProjectSaver::fromJson(ProjectSaver::parse(p_text)));
	}
	catch (const std::exception&)
	{
		return {};
	}
	if (l_copied->m_nodes.empty())
	{
		return {};
	}

	Scene* l_scene = Scene::getSingleton();
	for (const auto& l_custom : l_copied->m_customNodes)
	{
		// The code may have changed since something was copied. What the scene has now is what people want then.
		const auto l_known = l_scene->m_customNodes.find(l_custom.first);
		l_known == l_scene->m_customNodes.end() ? l_scene->addCustomNode(l_custom.second) : l_copied->addCustomNode(l_known->second);
	}
	for (const auto& l_custom : l_copied->m_customMaterials)
	{
		const auto l_known = l_scene->m_customMaterials.find(l_custom.first);
		l_known == l_scene->m_customMaterials.end() ? l_scene->addCustomMaterial(l_custom.second) : l_copied->addCustomMaterial(l_known->second);
	}

	ImVec2 l_min = l_copied->m_nodes[0]->m_position, l_max = l_min;
	for (const Node* l_node : l_copied->m_nodes)
	{
		l_min = ImVec2(std::min(l_min.x, l_node->m_position.x), std::min(l_min.y, l_node->m_position.y));
		l_max = ImVec2(std::max(l_max.x, l_node->m_position.x), std::max(l_max.y, l_node->m_position.y));
	}
	const ImVec2 l_move(p_middle.x - (l_min.x + l_max.x) * 0.5f, p_middle.y - (l_min.y + l_max.y) * 0.5f);

	std::vector<int> l_IDs;
	std::map<const Node*, Node*> l_newNodes;
	for (const Node* l_node : l_copied->m_nodes)
	{
		Node* l_new = l_scene->addNode(l_node->m_type);
		l_new->m_parameters = l_node->m_parameters;
		l_new->m_text = l_node->m_text;
		l_new->m_position = ImVec2(l_node->m_position.x + l_move.x, l_node->m_position.y + l_move.y);
		if (l_node->is(NodeKind::OBJECT))
		{
			l_new->m_materialID = takeOverMaterial(*l_copied->getMaterial(l_node->m_materialID));
		}
		l_newNodes[l_node] = l_new;
		l_IDs.push_back(l_new->m_ID);
	}
	for (const Node* l_node : l_copied->m_nodes)
	{
		for (size_t i = 0; i < l_node->m_inputs.size(); i++)
		{
			if (l_node->m_inputs[i])
			{
				l_scene->connect(l_newNodes[l_node->m_inputs[i]], l_newNodes[l_node], (int)i);
			}
		}
	}
	return l_IDs;
}
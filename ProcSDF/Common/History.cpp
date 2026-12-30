#include "Common/History.h"
#include <algorithm>
#include <numeric>
#include "ImGUI/imgui.h"
#include "Common/ProjectSaver.h"
#include "Common/Timeline.h"
#include "GUI/NodeEditor.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

static const size_t STATE_LIMIT = 300;
static const size_t MEMORY_LIMIT = 20000000;
static const double SECONDS_BETWEEN_CHECKS = 0.2;

History* History::s_history = nullptr;

void History::update()
{
	const double l_now = ImGui::GetTime();
	if (!ImGui::IsAnyItemActive() && !ImGui::IsAnyMouseDown() && l_now - m_lastCheck > SECONDS_BETWEEN_CHECKS)
	{
		m_lastCheck = l_now;
		record(false);
	}
}

void History::addOpenedScene()
{
	record(true);
}

void History::record(bool p_isOpened)
{
	const Scene& l_scene = *Scene::getSingleton();
	State l_state = { ProjectSaver::write(ProjectSaver::toJson(l_scene), true), l_scene.m_camera, p_isOpened };
	if (!m_states.empty())
	{
		if (!p_isOpened)
		{
			m_states[m_current].m_camera = l_scene.m_camera;
		}
		if (l_state.m_scene == m_states[m_current].m_scene)
		{
			return;
		}
		m_states.resize(m_current + 1);
	}
	m_states.push_back(l_state);

	size_t l_size = std::accumulate(m_states.begin(), m_states.end(), (size_t)0, [](size_t p_sum, const State& p_state) {
		return p_sum + p_state.m_scene.size();
	});
	while (m_states.size() > 2 && (m_states.size() > STATE_LIMIT || l_size > MEMORY_LIMIT))
	{
		l_size -= m_states.front().m_scene.size();
		m_states.erase(m_states.begin());
	}
	m_current = m_states.size() - 1;
}

void History::restore(size_t p_index)
{
	const bool l_isOtherScene = m_states[std::max(p_index, m_current)].m_isOpened;
	m_current = p_index;
	const State& l_state = m_states[p_index];
	const Json::Value l_project = ProjectSaver::parse(l_state.m_scene);
	Scene* l_scene = ProjectSaver::fromJson(l_project);
	l_scene->m_camera = l_isOtherScene ? l_state.m_camera : Scene::getSingleton()->m_camera;
	Timeline::setLength(l_project.get("loop", Timeline::DEFAULT_LENGTH).asFloat());
	Scene::replaceSingleton(l_scene);
	if (l_isOtherScene)
	{
		NodeEditor::getSingleton()->reset();
		Renderer::getSingleton()->startNewScene();
	}
}

void History::undo()
{
	record(false);
	if (canUndo())
	{
		restore(m_current - 1);
	}
}

void History::redo()
{
	record(false);
	if (canRedo())
	{
		restore(m_current + 1);
	}
}
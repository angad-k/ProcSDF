#include "Common/History.h"
#include <algorithm>
#include <numeric>
#include "ImGUI/imgui.h"
#include "Common/Examples.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "Common/ShareLink.h"
#include "Common/Timeline.h"
#include "GUI/GUI.h"
#include "GUI/NodeEditor.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

static const size_t STATE_LIMIT = 300;
static const size_t MEMORY_LIMIT = 20000000;
static const double SECONDS_BETWEEN_CHECKS = 0.2;

// What is kept for the next time: a project, and whether it was still being opened.
static const std::string KEPT_SCENE = "scene";
static const std::string IS_OPENING = "opening";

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

void History::finishChange()
{
	if (!m_states.empty())
	{
		record(false);
	}
}

void History::addOpenedScene()
{
	record(true);
	m_isKept = false;
	m_example = -1;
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
	if (!p_isOpened)
	{
		keep();
	}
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
		m_example = -1;
		NodeEditor::getSingleton()->reset();
		Renderer::getSingleton()->startNewScene();
	}
	keep();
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

void History::keep()
{
	OS::remember(KEPT_SCENE, ProjectSaver::save(true));
	m_isKept = true;
}

void History::autosave()
{
	if (m_isKept)
	{
		keep();
	}
}

void History::openStartScene()
{
	const std::string l_kept = OS::recall(KEPT_SCENE);
	if (l_kept.empty() || !ProjectSaver::load(l_kept))
	{
		openExample(0);
	}
	else if (!OS::recall(IS_OPENING).empty())
	{
		openExample(0);
		m_hasSkippedScene = true;
	}
	else
	{
		m_isKept = true;
		OS::remember(IS_OPENING, "yes");
		return;
	}
	OS::remember(IS_OPENING, "");
}

bool History::openExample(int p_index)
{
	const bool l_isOpen = ProjectSaver::load(ShareLink::unpack(getExamples().at(p_index).m_packedScene));
	if (l_isOpen)
	{
		m_example = p_index;
	}
	return l_isOpen;
}

void History::onReady()
{
	OS::remember(IS_OPENING, "");
	if (m_hasSkippedScene)
	{
		// Before the first picture nobody could see this, and it goes away after a few seconds.
		m_hasSkippedScene = false;
		GUI::getSingleton()->notify("Your last scene didn't finish loading last time, so this is a fresh start. Undo brings it back.");
	}
}

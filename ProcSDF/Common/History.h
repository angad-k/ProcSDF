#pragma once
#include <string>
#include <vector>
#include "Rendering/Camera.h"

// Remembers what the scene was like, so that every change can be taken back. Opening another scene is a change too, so
// nobody loses what they had before.
class History
{
private:
	static History* s_history;

	struct State
	{
		std::string m_scene;
		Camera m_camera;
		// Whether another scene was opened here. Going past that also moves the camera.
		bool m_isOpened = false;
	};
	std::vector<State> m_states;
	size_t m_current = 0;
	double m_lastCheck = 0.0;

	void record(bool p_isOpened);
	void restore(size_t p_index);
public:
	static History* getSingleton() {
		if (!s_history)
		{
			s_history = new History();
		}
		return s_history;
	}

	// Notices changes by itself, as soon as nobody is in the middle of one. Call it once per frame.
	void update();
	// Call it when another scene was opened.
	void addOpenedScene();

	bool canUndo() const
	{
		return m_current > 0;
	}
	bool canRedo() const
	{
		return m_current + 1 < m_states.size();
	}
	void undo();
	void redo();
};
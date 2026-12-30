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
	// Whether the scene that is open is also the one that gets opened next time.
	bool m_isKept = false;
	int m_example = -1;
	// Whether the last scene was left out because it didn't finish loading.
	bool m_hasSkippedScene = false;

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
	// Call it before another scene takes the place of this one, because people can still be in the middle of a change.
	void finishChange();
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

	// Opens the scene that was edited last, or the first example.
	void openStartScene();
	bool openExample(int p_index);
	// The example that is open, or -1 if it is something else.
	int getExample() const
	{
		return m_example;
	}
	// Call it when the first picture is there, which proves that the scene didn't crash the graphics card.
	void onReady();
	// Opens this scene again the next time. Edits do that by themselves.
	void keep();
	// The same if it is already kept, for where the camera is.
	void autosave();
};
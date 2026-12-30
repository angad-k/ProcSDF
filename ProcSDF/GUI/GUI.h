#pragma once
#include <string>
#include "ImGUI/imgui.h"
struct GLFWwindow;

// The window: the picture on the left, the nodes on the right, and next to them the panel for what is selected.
class GUI
{
private:
	static GUI* s_gui;

	GLFWwindow* m_window = nullptr;
	// How many pixels the screen has for every one that we lay out.
	float m_pixelScale = 0.0f;

	// How much of the width belongs to the picture.
	float m_pictureShare;
	bool m_isSceneOnly = false;
	bool m_isEditorHidden = false;

	std::string m_notification;
	bool m_isNotificationError = false;
	// How many seconds it stays, and when that was last counted.
	double m_notificationTime = 0.0;
	double m_notificationCheck = 0.0;

	double m_awakeUntil = 0.0;
	// When frames take very long, that time can be over before there was a single one.
	int m_awakeFrames = 0;
	double m_lastFrame = 0.0;
	int m_windowWidth = 0;
	int m_windowHeight = 0;

	bool createWindow();
	void updateFonts();
	void handleShortcuts();
	void drawEditor();
	void drawPictureCard(const ImVec2& p_corner, const ImVec2& p_size);
	void drawDivider(const ImVec2& p_corner, const ImVec2& p_size);

	GUI();
	void updateNotification();

public:
	~GUI();

	static GUI* getSingleton() {
		if (!s_gui)
		{
			s_gui = new GUI();
		}
		return s_gui;
	}

	GLFWwindow* getWindow()
	{
		return m_window;
	}

	// The size of the picture in pixels.
	int getRenderWidth() const;
	int getRenderHeight() const;

	// Shows only the picture, for screens that are too small for the editor.
	void setSceneOnly(bool p_isSceneOnly)
	{
		m_isSceneOnly = p_isSceneOnly;
	}
	bool isSceneOnly() const
	{
		return m_isSceneOnly;
	}
	// Lets the picture fill the window until someone wants the editor back.
	void setEditorHidden(bool p_isHidden)
	{
		m_isEditorHidden = p_isHidden;
	}
	bool isEditorHidden() const
	{
		return m_isEditorHidden;
	}

	// Shows a message for a few seconds.
	void notify(const std::string& p_message, bool p_isError = false);
	void clearNotification()
	{
		m_notification.clear();
	}
	const std::string& getNotification() const
	{
		return m_notification;
	}
	bool isNotificationError() const
	{
		return m_isNotificationError;
	}

	// How a shortcut is written on this computer, for instance Ctrl+S or Cmd+S.
	static std::string getShortcut(const std::string& p_key);

	// Whether something can look different than in the last frame. If not, the last frame can stay on the screen.
	bool needsFrame();
	// Needs frames for a while, because something changed that this class doesn't know about.
	void keepAwake();

	// set up the frame - sets up the GUI. doesn't render it.
	void setupFrame();

	// renders the GUI.
	void renderFrame();
};

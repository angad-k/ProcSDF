#pragma once
#include <string>
#include "ImGUI/imgui.h"
struct GLFWwindow;

class GUI
{
private:
	static GUI* s_gui;

	GLFWwindow* m_window = nullptr;
	ImFont* m_regularFont = nullptr;
	ImFont* m_mediumFont = nullptr;
	// How many pixels the screen has for every one that we lay out.
	float m_pixelScale = 0.0f;

	float m_sidebarWidth = 550.0f;
	float m_sceneHeight = 500.0f;
	int m_renderWidth = 0;
	int m_renderHeight = 0;
	bool m_isSceneOnly = false;

	std::string m_notification;
	bool m_isNotificationError = false;
	double m_notificationEnd = 0.0;

	double m_awakeUntil = 0.0;
	int m_windowWidth = 0;
	int m_windowHeight = 0;

	bool createWindow();
	void setupStyle();
	void updateFonts();
	void drawLayout();
	void drawScene(const ImVec2& p_size);

	GUI();
public:
	~GUI();

	static GUI* getSingleton() {
		if (!s_gui)
		{
			s_gui = new GUI();
		}
		return s_gui;
	}

	void pushMediumFont()
	{
		ImGui::PushFont(m_mediumFont);
	}

	GLFWwindow* getWindow()
	{
		return m_window;
	}

	// The size of the picture in pixels.
	int getRenderWidth() const
	{
		return m_renderWidth;
	}
	int getRenderHeight() const
	{
		return m_renderHeight;
	}

	// Shows only the picture, for screens that are too small for the editor.
	void setSceneOnly(bool p_isSceneOnly)
	{
		m_isSceneOnly = p_isSceneOnly;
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

	// Whether something can look different than in the last frame. If not, the last frame can stay on the screen.
	bool needsFrame();
	// Needs frames for a while, because something changed that this class doesn't know about.
	void keepAwake();

	// set up the frame - sets up the GUI. doesn't render it.
	void setupFrame();

	// renders the GUI.
	void renderFrame();
};

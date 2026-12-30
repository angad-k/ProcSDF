#include "GUI/GUI.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "Common/gl.h"
#include <GLFW/glfw3.h>
#ifdef __EMSCRIPTEN__
#include <GLFW/emscripten_glfw3.h>
#endif
#include "ImGUI/imgui_internal.h"
#include "ImGUI/imgui_impl_glfw.h"
#include "ImGUI/imgui_impl_opengl3.h"
#include "ImGUI/imnodes.h"
#include "Common/logger.h"
#include "GUI/Handles.h"
#include "GUI/Inspector.h"
#include "GUI/ItemFinder.h"
#include "GUI/NodeEditor.h"
#include "GUI/Theme.h"
#include "Common/Timeline.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

// More pixels than this take longer than they are worth. Phones have the sharpest screens and the slowest GPUs.
static const float MAXIMUM_PIXELS = 3.0e6f;

GUI* GUI::s_gui = nullptr;

static void glfwErrorCallback(int p_error, const char* p_description)
{
	fprintf(stderr, "Glfw Error %d: %s\n", p_error, p_description);
}

GUI::GUI()
{
	if (!createWindow())
	{
		ERR("Failed to open a window with OpenGL.");
		std::exit(1);
	}
}

GUI::~GUI()
{
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImNodes::DestroyContext();
	ImGui::DestroyContext();

	glfwDestroyWindow(m_window);
	glfwTerminate();
}

bool GUI::createWindow()
{
	glfwSetErrorCallback(glfwErrorCallback);
	if (!glfwInit())
	{
		return false;
	}

#ifdef __EMSCRIPTEN__
	const char* l_glslVersion = "#version 300 es";
	glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
	// This is the version of WebGL. Without it the extensions of WebGL 2 stay hidden.
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
	m_window = glfwCreateWindow(1280, 720, "ProcSDF", nullptr, nullptr);
	if (!m_window)
	{
		return false;
	}
	glfwMakeContextCurrent(m_window);
	emscripten_glfw_make_canvas_resizable(m_window, "window", nullptr);

	// Leaves the browser its own shortcuts. Without this even reloading the page wouldn't work.
	emscripten::glfw3::AddBrowserKeyCallback([](GLFWwindow*, int p_key, int, int, int p_mods) {
		const bool l_isFunctionKey = p_key >= GLFW_KEY_F1 && p_key <= GLFW_KEY_F25;
		const bool l_isShortcut = p_mods & (GLFW_MOD_CONTROL | GLFW_MOD_SUPER | GLFW_MOD_ALT);
		const bool l_isOurs = p_key == GLFW_KEY_A || p_key == GLFW_KEY_Y || p_key == GLFW_KEY_Z;
		return l_isFunctionKey || (l_isShortcut && !l_isOurs);
	});
#else
	const char* l_glslVersion = "#version 330 core";
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	GLFWmonitor* l_monitor = glfwGetPrimaryMonitor();
	const GLFWvidmode* l_mode = glfwGetVideoMode(l_monitor);
	m_window = glfwCreateWindow(l_mode->width, l_mode->height, "ProcSDF", l_monitor, nullptr);
	if (!m_window)
	{
		return false;
	}
	glfwMakeContextCurrent(m_window);
	if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
	{
		return false;
	}
#endif
	glfwSwapInterval(1);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImNodes::CreateContext();
	ImGuiIO& l_io = ImGui::GetIO();
	l_io.ConfigDragClickToInputText = true;
	// The layout is always the same, so there is nothing to remember in a file.
	l_io.IniFilename = nullptr;

	theme::applyStyle();
	ImGui_ImplGlfw_InitForOpenGL(m_window, true);
	ImGui_ImplOpenGL3_Init(l_glslVersion);
	return true;
}

// Makes the fonts again when the screen gets a different density, so that text stays sharp.
void GUI::updateFonts()
{
	int l_windowWidth, l_windowHeight, l_pixelWidth, l_pixelHeight;
	glfwGetWindowSize(m_window, &l_windowWidth, &l_windowHeight);
	glfwGetFramebufferSize(m_window, &l_pixelWidth, &l_pixelHeight);
	const float l_scale = l_windowWidth > 0 && l_pixelWidth > 0 ? (float)l_pixelWidth / l_windowWidth : 1.0f;
	if (std::fabs(l_scale - m_pixelScale) < 0.01f)
	{
		return;
	}
	const bool l_isFirstTime = m_pixelScale == 0.0f;
	m_pixelScale = l_scale;

	theme::loadFonts(l_scale);
	if (!l_isFirstTime)
	{
		ImGui_ImplOpenGL3_DestroyFontsTexture();
		ImGui_ImplOpenGL3_CreateFontsTexture();
	}
}

void GUI::notify(const std::string& p_message, bool p_isError)
{
	m_notification = p_message;
	m_isNotificationError = p_isError;
	m_notificationEnd = glfwGetTime() + 6.0;
}

void GUI::keepAwake()
{
	m_awakeUntil = glfwGetTime() + 1.0;
}

bool GUI::needsFrame()
{
	glfwPollEvents();
	int l_width, l_height;
	glfwGetFramebufferSize(m_window, &l_width, &l_height);
	if (l_width != m_windowWidth || l_height != m_windowHeight || !ImGui::GetCurrentContext()->InputEventsQueue.empty()
		|| ImGui::IsAnyItemActive() || theme::isAnimating() || !m_notification.empty() || Renderer::getSingleton()->isBusy()
		|| (Timeline::isPlaying() && Scene::getSingleton()->hasMotion()))
	{
		m_windowWidth = l_width;
		m_windowHeight = l_height;
		keepAwake();
	}
	return glfwGetTime() < m_awakeUntil;
}

void GUI::setupFrame()
{
	updateFonts();
	if (glfwGetTime() > m_notificationEnd)
	{
		m_notification.clear();
	}

	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	ItemFinder::startFrame();
	ImGui::NewFrame();
	theme::startFrame();

	ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	if (m_isSceneOnly)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	}
	ImGui::Begin("ProcSDF", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoBringToFrontOnFocus);
	if (m_isSceneOnly)
	{
		drawScene(ImGui::GetContentRegionAvail());
	}
	else
	{
		drawLayout();
	}
	ImGui::End();
	ImGui::PopStyleVar(m_isSceneOnly ? 3 : 1);
}

void GUI::drawLayout()
{
	// Neither side can be dragged off the screen, also when the window gets smaller.
	const ImVec2 l_available = ImGui::GetContentRegionAvail();
	const float l_sidebarWidth = std::max(std::min(m_sidebarWidth, l_available.x - 300.0f), 200.0f);
	const float l_sceneHeight = std::max(std::min(m_sceneHeight, l_available.y - 100.0f), 100.0f);

	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
	ImGui::BeginChild("Scene and Inspector", ImVec2(l_sidebarWidth, -1), true);
	{
		ImGui::BeginChild("Scene", ImVec2(l_sidebarWidth, l_sceneHeight), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		drawScene(ImGui::GetContentRegionAvail());
		ImGui::EndChild();

		ImGui::Button("  ", ImVec2(l_sidebarWidth, 4.0f));
		if (ImGui::IsItemActive())
		{
			m_sceneHeight = l_sceneHeight + ImGui::GetIO().MouseDelta.y;
		}

		ImGui::BeginChild("Inspector", ImVec2(l_sidebarWidth, -1));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
		Inspector::getSingleton()->draw();
		ImGui::PopStyleVar();
		ImGui::EndChild();
	}
	ImGui::EndChild();
	ImGui::SameLine();

	ImGui::Button(" ", ImVec2(4.0f, -1));
	if (ImGui::IsItemActive())
	{
		m_sidebarWidth = l_sidebarWidth + ImGui::GetIO().MouseDelta.x;
	}
	ImGui::SameLine();
	ImGui::BeginChild("Node Editor", ImVec2(0, -1), false);
	{
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
		NodeEditor::getSingleton()->draw();
		ImGui::PopStyleVar();
	}
	ImGui::EndChild();
	ImGui::PopStyleVar();
}

// The picture. Dragging it turns the camera, the right or middle button moves it sideways and the wheel moves it closer.
void GUI::drawScene(const ImVec2& p_size)
{
	if (p_size.x < 1.0f || p_size.y < 1.0f)
	{
		return;
	}
	Renderer* l_renderer = Renderer::getSingleton();
	const float l_pixels = p_size.x * p_size.y * m_pixelScale * m_pixelScale;
	const float l_renderScale = m_pixelScale * std::min(std::sqrt(MAXIMUM_PIXELS / l_pixels), 1.0f);
	m_renderWidth = std::max((int)std::lround(p_size.x * l_renderScale), 1);
	m_renderHeight = std::max((int)std::lround(p_size.y * l_renderScale), 1);

	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	ImGui::InvisibleButton("Picture", p_size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);

	// A picture that is being exported can have another shape than this one.
	ImVec2 l_size = p_size;
	if (l_renderer->isExporting())
	{
		const float l_scale = std::min(p_size.x / l_renderer->getWidth(), p_size.y / l_renderer->getHeight());
		l_size = ImVec2(l_renderer->getWidth() * l_scale, l_renderer->getHeight() * l_scale);
	}
	const ImVec2 l_start(l_corner.x + (p_size.x - l_size.x) * 0.5f, l_corner.y + (p_size.y - l_size.y) * 0.5f);
	ImGui::GetWindowDrawList()->AddImage((ImTextureID)(intptr_t)l_renderer->getRenderTexture(),
		l_start, ImVec2(l_start.x + l_size.x, l_start.y + l_size.y), ImVec2(0, 1), ImVec2(1, 0));

	const ImGuiIO& l_io = ImGui::GetIO();
	Camera& l_camera = Scene::getSingleton()->m_camera;
	const std::vector<int> l_selection = NodeEditor::getSingleton()->getSelection();
	const bool l_hasHandles = !m_isSceneOnly && !l_renderer->isExporting() && l_selection.size() == 1;
	const bool l_isHandled = l_hasHandles && Handles::getSingleton()->draw(l_selection[0], l_corner, p_size);
	if (ImGui::IsItemActive() && !l_isHandled)
	{
		const float l_side = std::min(p_size.x, p_size.y);
		const float l_x = l_io.MouseDelta.x / l_side, l_y = l_io.MouseDelta.y / l_side;
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && !l_io.KeyShift)
		{
			l_camera.orbit(l_x, l_y);
		}
		else
		{
			l_camera.pan(l_x, l_y, Scene::getSingleton()->getSettingNumber("camera", "focal"));
		}
	}
	if (ImGui::IsItemHovered() && l_io.MouseWheel != 0.0f)
	{
		l_camera.zoom(std::pow(0.9f, l_io.MouseWheel));
	}
}

void GUI::renderFrame()
{
	ImGui::Render();
	int l_displayW, l_displayH;
	glfwGetFramebufferSize(m_window, &l_displayW, &l_displayH);
	glViewport(0, 0, l_displayW, l_displayH);
	const ImVec4 l_background = ImGui::ColorConvertU32ToFloat4(theme::BACKGROUND);
	glClearColor(l_background.x, l_background.y, l_background.z, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

	// Browsers do this by themselves.
#ifndef __EMSCRIPTEN__
	glfwSwapBuffers(m_window);
#endif
}

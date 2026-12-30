#include "GUI/GUI.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "Common/gl.h"
#include <GLFW/glfw3.h>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <GLFW/emscripten_glfw3.h>
#endif
#include "ImGUI/imgui_internal.h"
#include "ImGUI/imgui_impl_glfw.h"
#include "ImGUI/imgui_impl_opengl3.h"
#include "Common/History.h"
#include "Common/logger.h"
#include "Common/ProjectSaver.h"
#include "Common/Timeline.h"
#include "GUI/CodeEditor.h"
#include "GUI/Dialogs.h"
#include "GUI/Field.h"
#include "GUI/Inspector.h"
#include "GUI/ItemFinder.h"
#include "GUI/MeshDialog.h"
#include "GUI/MotionCard.h"
#include "GUI/NodeEditor.h"
#include "GUI/PictureView.h"
#include "GUI/PlayBar.h"
#include "GUI/Theme.h"
#include "GUI/TopBar.h"
#include "GUI/Tour.h"
#include "GUI/VideoDialog.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

static const float GAP = 10.0f;
static const float PANEL_WIDTH = 290.0f;
static const float DEFAULT_PICTURE_SHARE = 0.44f;
// Below this width the panel goes under the picture.
static const float NARROW_WIDTH = 980.0f;
// How many seconds a key has to be down until it repeats.
static const float KEY_REPEAT_DELAY = 0.275f;

GUI* GUI::s_gui = nullptr;

static void glfwErrorCallback(int p_error, const char* p_description)
{
	fprintf(stderr, "Glfw Error %d: %s\n", p_error, p_description);
}

GUI::GUI() : m_pictureShare(DEFAULT_PICTURE_SHARE)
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
	ImGui::DestroyContext();

	glfwDestroyWindow(m_window);
	glfwTerminate();
}

#ifdef __EMSCRIPTEN__
// The letter on the key that is being pressed as a number from 0 to 25, or -1.
EM_JS(int, getPressedLetter, (), {
	const key = window.event && window.event.key;
	return key && /^[a-z]$/i.test(key) ? key.toLowerCase().charCodeAt(0) - 97 : -1;
});
#endif

// GLFW names keys after their place on an American keyboard. Shortcuts go by what is printed on them, because Z and Y are the
// other way round on a German keyboard, for example. What a key was when it got pressed is remembered until it is let go.
static int s_meanings[GLFW_KEY_LAST + 1];

static void onKey(GLFWwindow* p_window, int p_key, int p_scancode, int p_action, int p_modifiers)
{
	if (p_key >= GLFW_KEY_SPACE && p_key <= GLFW_KEY_LAST)
	{
		if (p_action == GLFW_PRESS)
		{
			s_meanings[p_key] = p_key;
#ifdef __EMSCRIPTEN__
			const int l_letter = getPressedLetter();
			if (l_letter >= 0)
			{
				s_meanings[p_key] = GLFW_KEY_A + l_letter;
			}
#else
			const char* l_name = glfwGetKeyName(p_key, p_scancode);
			if (l_name && l_name[0] >= 'a' && l_name[0] <= 'z' && l_name[1] == 0)
			{
				s_meanings[p_key] = GLFW_KEY_A + (l_name[0] - 'a');
			}
#endif
		}
		if (s_meanings[p_key] != 0)
		{
			p_key = s_meanings[p_key];
		}
	}
	ImGui_ImplGlfw_KeyCallback(p_window, p_key, p_scancode, p_action, p_modifiers);
}

#ifdef __EMSCRIPTEN__
// Whether the browser should get a key itself. Without this even reloading the page wouldn't work. It is asked after onKey.
static bool isBrowserKey(GLFWwindow*, int p_key, int, int, int p_modifiers)
{
	if (p_key >= GLFW_KEY_SPACE && p_key <= GLFW_KEY_LAST && s_meanings[p_key] != 0)
	{
		p_key = s_meanings[p_key];
	}
	if (p_key >= GLFW_KEY_F1 && p_key <= GLFW_KEY_F25)
	{
		return true;
	}
	if (!(p_modifiers & (GLFW_MOD_CONTROL | GLFW_MOD_SUPER | GLFW_MOD_ALT)))
	{
		return false;
	}
	// Copying and pasting also needs the browser, because it is the only one with access to the clipboard.
	const bool l_isOurs = p_key == GLFW_KEY_Z || (!(p_modifiers & GLFW_MOD_SHIFT)
		&& (p_key == GLFW_KEY_Y || p_key == GLFW_KEY_A || p_key == GLFW_KEY_D || p_key == GLFW_KEY_O || p_key == GLFW_KEY_S));
	return !l_isOurs || (p_modifiers & GLFW_MOD_ALT);
}
#endif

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
	emscripten_glfw_make_canvas_resizable(m_window, "#stage", nullptr);
	emscripten::glfw3::AddBrowserKeyCallback(isBrowserKey);
#else
	const char* l_glslVersion = "#version 330 core";
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);

	// The size is for when it isn't maximized anymore.
	const GLFWvidmode* l_mode = glfwGetVideoMode(glfwGetPrimaryMonitor());
	m_window = glfwCreateWindow(l_mode ? l_mode->width * 3 / 4 : 1280, l_mode ? l_mode->height * 3 / 4 : 720, "ProcSDF", nullptr, nullptr);
	if (!m_window)
	{
		return false;
	}
	glfwSetWindowSizeLimits(m_window, 700, 480, GLFW_DONT_CARE, GLFW_DONT_CARE);
	glfwMakeContextCurrent(m_window);
	if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
	{
		return false;
	}
#endif
	glfwSwapInterval(1);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& l_io = ImGui::GetIO();
	l_io.ConfigDragClickToInputText = true;
	// The layout is always the same, so there is nothing to remember in a file.
	l_io.IniFilename = nullptr;
#ifdef __EMSCRIPTEN__
	l_io.ConfigMacOSXBehaviors = emscripten::glfw3::IsRuntimePlatformApple();
#endif

	theme::applyStyle();
	ImGui_ImplGlfw_InitForOpenGL(m_window, true);
	glfwSetKeyCallback(m_window, onKey);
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

int GUI::getRenderWidth() const
{
	return PictureView::getWidth();
}

int GUI::getRenderHeight() const
{
	return PictureView::getHeight();
}

// For a blinking cursor, and for a message that goes away after a while.
static const double SECONDS_BETWEEN_SLOW_FRAMES = 0.2;

void GUI::notify(const std::string& p_message, bool p_isError)
{
	m_notification = p_message;
	m_isNotificationError = p_isError;
	m_notificationTime = p_isError ? 12.0 : 5.0;
	m_notificationCheck = glfwGetTime();
	keepAwake();
}

// Time only counts while there are frames, so that nobody misses something because the page was busy.
void GUI::updateNotification()
{
	if (m_notification.empty())
	{
		return;
	}
	const double l_now = glfwGetTime();
	m_notificationTime -= std::min(l_now - m_notificationCheck, 2.0 * SECONDS_BETWEEN_SLOW_FRAMES);
	m_notificationCheck = l_now;
	if (m_notificationTime <= 0.0)
	{
		m_notification.clear();
		keepAwake();
	}
}

void GUI::keepAwake()
{
	m_awakeUntil = glfwGetTime() + 1.0;
	m_awakeFrames = 3;
}

bool GUI::needsFrame()
{
	glfwPollEvents();
	int l_width, l_height;
	glfwGetFramebufferSize(m_window, &l_width, &l_height);
	const double l_now = glfwGetTime();
	const ImGuiContext& l_context = *ImGui::GetCurrentContext();
	// A field that someone could type into only has a blinking cursor.
	const bool l_isTyping = l_context.ActiveId != 0 && l_context.ActiveId == l_context.InputTextState.ID && !ImGui::IsAnyMouseDown();
	if (l_width != m_windowWidth || l_height != m_windowHeight || !l_context.InputEventsQueue.empty()
		|| (ImGui::IsAnyItemActive() && !l_isTyping) || theme::isAnimating() || Renderer::getSingleton()->isBusy()
		|| (Timeline::isPlaying() && Scene::getSingleton()->hasMotion()))
	{
		m_windowWidth = l_width;
		m_windowHeight = l_height;
		keepAwake();
	}
	const bool l_isSlowFrame = (l_isTyping || !m_notification.empty()) && l_now - m_lastFrame > SECONDS_BETWEEN_SLOW_FRAMES;
	if (l_now >= m_awakeUntil && m_awakeFrames == 0 && !l_isSlowFrame)
	{
		return false;
	}
	m_awakeFrames = std::max(m_awakeFrames - 1, 0);
	m_lastFrame = l_now;
	return true;
}

std::string GUI::getShortcut(const std::string& p_key)
{
	return (ImGui::GetIO().ConfigMacOSXBehaviors ? "Cmd+" : "Ctrl+") + p_key;
}

void GUI::handleShortcuts()
{
	const ImGuiIO& l_io = ImGui::GetIO();
	NodeEditor* l_editor = NodeEditor::getSingleton();
	if (m_isSceneOnly || l_io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup))
	{
		return;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !field::isDragging() && !MotionCard::close())
	{
		if (CodeEditor::isOpen() && !m_isEditorHidden)
		{
			CodeEditor::close();
		}
		else if (!l_editor->cancel())
		{
			m_isEditorHidden = false;
		}
	}
	if (ImGui::IsAnyMouseDown() || l_io.KeyAlt)
	{
		return;
	}

	// The rest is for nodes that people can see.
	const bool l_hasNodes = !m_isEditorHidden && !CodeEditor::isOpen();
	const auto l_isPressed = [](ImGuiKey p_key, bool p_canRepeat = false) { return ImGui::IsKeyPressed(p_key, p_canRepeat); };
	const bool l_isCommand = l_io.ConfigMacOSXBehaviors ? l_io.KeySuper : l_io.KeyCtrl;
	if (l_isCommand)
	{
		if (l_isPressed(ImGuiKey_Z, true) || l_isPressed(ImGuiKey_Y, true))
		{
			if (l_io.KeyShift || ImGui::IsKeyDown(ImGuiKey_Y))
			{
				History::getSingleton()->redo();
			}
			else
			{
				History::getSingleton()->undo();
			}
		}
		else if (l_io.KeyShift)
		{
			// The browser has its own use for these.
			return;
		}
		else if (l_isPressed(ImGuiKey_S))
		{
			ProjectSaver::saveProject();
		}
		else if (l_isPressed(ImGuiKey_O))
		{
			ProjectSaver::openProject();
		}
		else if (!l_hasNodes)
		{
			return;
		}
		else if (l_isPressed(ImGuiKey_C))
		{
			l_editor->copySelection();
		}
		else if (l_isPressed(ImGuiKey_X))
		{
			l_editor->cutSelection();
		}
		else if (l_isPressed(ImGuiKey_V, true))
		{
			l_editor->paste();
		}
		else if (l_isPressed(ImGuiKey_D, true))
		{
			l_editor->duplicateSelection();
		}
		else if (l_isPressed(ImGuiKey_A))
		{
			l_editor->selectAll();
		}
		return;
	}

	if (l_io.KeyCtrl || l_io.KeySuper)
	{
		return;
	}
	if (l_io.KeyShift && l_isPressed(ImGuiKey_Slash))
	{
		Dialogs::open(Dialogs::Kind::SHORTCUTS);
	}
	else if (!l_hasNodes)
	{
		return;
	}
	else if (l_isPressed(ImGuiKey_Delete) || l_isPressed(ImGuiKey_Backspace))
	{
		l_editor->deleteSelection();
	}
	else if (l_isPressed(ImGuiKey_F))
	{
		l_editor->showAll();
	}
	else if (l_isPressed(ImGuiKey_Tab))
	{
		l_editor->openAddMenu();
	}
}

// ImGui hears about pressing and letting go of a key in different frames. Slow ones would make it look as if the key was held
// down, so it always takes a few frames until a key repeats.
static void adjustKeyRepeat()
{
	static float s_slowestFrame = 0.0f;
	ImGuiIO& l_io = ImGui::GetIO();
	s_slowestFrame = std::max(std::min(l_io.DeltaTime, 0.5f), s_slowestFrame * 0.8f);
	l_io.KeyRepeatDelay = std::max(KEY_REPEAT_DELAY, 4.0f * s_slowestFrame);
}

void GUI::setupFrame()
{
	updateFonts();
	updateNotification();

	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplGlfw_NewFrame();
	adjustKeyRepeat();
	ItemFinder::startFrame();
	ImGui::NewFrame();
	theme::startFrame();
	handleShortcuts();

	const ImVec2 l_size = ImGui::GetIO().DisplaySize;
	ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
	ImGui::SetNextWindowSize(l_size);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("ProcSDF", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
	if (m_isSceneOnly || m_isEditorHidden)
	{
		PictureView::draw(l_size, m_pixelScale, 0.0f, ImDrawFlags_RoundCornersNone);
	}
	else
	{
		drawEditor();
	}
	ImGui::End();
	ImGui::PopStyleVar(2);
	Dialogs::draw();
	VideoDialog::draw();
	MeshDialog::draw();
	Tour::draw();
}

void GUI::drawEditor()
{
	const ImVec2 l_size = ImGui::GetIO().DisplaySize;
	TopBar::draw(l_size.x);

	const float l_top = TopBar::HEIGHT, l_height = l_size.y - l_top - GAP;
	const bool l_isNarrow = l_size.x < NARROW_WIDTH;
	const float l_panelSpace = l_isNarrow ? 0.0f : PANEL_WIDTH + GAP;
	// Neither side can be dragged off the screen, also when the window gets smaller.
	const float l_most = l_size.x - 3.0f * GAP - l_panelSpace - 280.0f;
	const float l_left = std::max(std::min(m_pictureShare * l_size.x, l_most), 260.0f);
	const float l_pictureHeight = l_isNarrow ? std::floor(l_height * 0.55f) : l_height;
	const auto l_startPart = [](const char* p_ID, float p_x, float p_y, float p_width, float p_height) {
		ImGui::SetCursorPos(ImVec2(p_x, p_y));
		ImGui::BeginChild(p_ID, ImVec2(p_width, p_height), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	};

	drawPictureCard(ImVec2(GAP, l_top), ImVec2(std::floor(l_left), l_pictureHeight));
	const float l_canvasStart = GAP + std::floor(l_left) + GAP, l_canvasEnd = l_size.x - GAP - l_panelSpace;
	drawDivider(ImVec2(l_canvasStart - GAP, l_top), ImVec2(GAP, l_height));

	l_startPart("Nodes", l_canvasStart, l_top, l_canvasEnd - l_canvasStart, l_height);
	if (!CodeEditor::draw())
	{
		NodeEditor::getSingleton()->draw();
	}
	ImGui::EndChild();

	const ImVec2 l_panel(l_isNarrow ? GAP : l_canvasEnd + GAP, l_isNarrow ? l_top + l_pictureHeight + GAP : l_top);
	const ImVec2 l_panelSize(l_isNarrow ? std::floor(l_left) : PANEL_WIDTH, l_isNarrow ? l_height - l_pictureHeight - GAP : l_height);
	ImGui::GetWindowDrawList()->AddRectFilled(l_panel, ImVec2(l_panel.x + l_panelSize.x, l_panel.y + l_panelSize.y), theme::PANEL, theme::CARD_ROUNDING);
	l_startPart("Panel", l_panel.x, l_panel.y, l_panelSize.x, l_panelSize.y);
	Inspector::getSingleton()->draw();
	ImGui::EndChild();
}

// The picture with the bar for motion below it.
void GUI::drawPictureCard(const ImVec2& p_corner, const ImVec2& p_size)
{
	ImGui::GetWindowDrawList()->AddRectFilled(p_corner, ImVec2(p_corner.x + p_size.x, p_corner.y + p_size.y), theme::PANEL, theme::CARD_ROUNDING);
	ImGui::SetCursorPos(p_corner);
	ImGui::BeginChild("Picture card", p_size, false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	const float l_pictureHeight = p_size.y - PlayBar::HEIGHT;
	PictureView::draw(ImVec2(p_size.x, l_pictureHeight), m_pixelScale, theme::CARD_ROUNDING, ImDrawFlags_RoundCornersTop);
	ImGui::SetCursorPos(ImVec2(GAP, l_pictureHeight));
	ImGui::BeginChild("Motion", ImVec2(p_size.x - 2.0f * GAP, PlayBar::HEIGHT), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	PlayBar::draw();
	ImGui::EndChild();
	ImGui::EndChild();
}

// The gap between the picture and the nodes can be dragged.
void GUI::drawDivider(const ImVec2& p_corner, const ImVec2& p_size)
{
	ImGui::SetCursorPos(p_corner);
	ImGui::InvisibleButton("Divider", p_size);
	const bool l_isActive = ImGui::IsItemActive(), l_isHovered = ImGui::IsItemHovered();
	if (l_isActive || l_isHovered)
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
	}
	if (l_isHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
	{
		m_pictureShare = DEFAULT_PICTURE_SHARE;
	}
	else if (l_isActive && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f))
	{
		m_pictureShare = (ImGui::GetIO().MousePos.x - 1.5f * GAP) / ImGui::GetIO().DisplaySize.x;
	}
	const float l_state = theme::animate(ImGui::GetItemID(), l_isActive ? 1.0f : l_isHovered ? 0.7f : 0.0f, 0.0f);
	const ImVec2 l_middle(p_corner.x + p_size.x * 0.5f, p_corner.y + p_size.y * 0.5f);
	const float l_length = 18.0f + 14.0f * l_state;
	ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(l_middle.x - 2.0f, l_middle.y - l_length), ImVec2(l_middle.x + 2.0f, l_middle.y + l_length),
		theme::mix(theme::HOVER, theme::PINK, l_state), 2.0f);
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

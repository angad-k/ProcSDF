#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/TopBar.h"
#include <algorithm>
#include <cmath>
#include <string>
#include "ImGUI/imgui_internal.h"
#include "Common/History.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "Common/ShareLink.h"
#include "GUI/Dialogs.h"
#include "GUI/GUI.h"
#include "GUI/Inspector.h"
#include "GUI/MeshDialog.h"
#include "GUI/Theme.h"
#include "GUI/Tour.h"
#include "GUI/VideoDialog.h"
#include "Scene/Surprise.h"

static const float MARGIN = 14.0f;
static const float LOGO_SIZE = 34.0f;
static const float BUTTON_GAP = 4.0f;
static const float GROUP_GAP = 14.0f;
// The space that a button has around its text, and its width without a text.
static const float BUTTON_PADDING = 26.0f;
static const float BUTTON_WITHOUT_TEXT = 42.0f;
// The other buttons are this high because of their edge at the bottom.
static const float ICON_BUTTON_SIZE = theme::ROW_SIZE + 3.0f;
static const char* const NAME = "ProcSDF";
static const float NAME_SIZE = 25.0f;

// The parts whose labels disappear when it gets narrow, the least important ones first.
enum Part
{
	FILES,
	EXAMPLES,
	EXPORT,
	SURPRISE,
	TITLE,
	SHARE,
	PART_COUNT
};

static float getWidth(const char* p_label, bool p_hasLabel)
{
	return p_hasLabel ? theme::getTextSize(std::string(ICON_PLUS "  ") + p_label, theme::TEXT_SIZE, true).x + BUTTON_PADDING : BUTTON_WITHOUT_TEXT;
}

// Without the label, resting on the button tells what it does.
static bool drawButton(const char* p_icon, const std::string& p_label, bool p_hasLabel, const std::string& p_explanation, theme::Look p_look = theme::Look::QUIET)
{
	const bool l_isPressed = theme::button(p_hasLabel ? p_icon + ("  " + p_label) : p_icon + ("##" + p_label), p_look, getWidth(p_label.c_str(), p_hasLabel));
	theme::tooltip(p_hasLabel ? p_explanation : p_explanation.empty() ? p_label : p_label + "  " + p_explanation);
	return l_isPressed;
}

static void startGroup(float& p_x, float p_width)
{
	ImGui::SetCursorPos(ImVec2(p_x, std::floor((TopBar::HEIGHT - ICON_BUTTON_SIZE) * 0.5f)));
	p_x += p_width;
}

static void drawExportMenu()
{
	if (!theme::beginMenu("Export menu", 230.0f))
	{
		return;
	}
	if (theme::menuItem(ICON_IMAGE, "Picture"))
	{
		Dialogs::open(Dialogs::Kind::EXPORT_PICTURE);
	}
	// The browser can take a while to say whether it makes videos. Nothing may move while someone is about to click.
	static bool s_hasVideo = false;
	if (ImGui::IsWindowAppearing())
	{
		s_hasVideo = VideoDialog::isAvailable();
	}
	if (s_hasVideo && theme::menuItem(ICON_FILM_STRIP, "Video"))
	{
		VideoDialog::open();
	}
	if (theme::menuItem(ICON_CUBE, "3D model"))
	{
		MeshDialog::open();
	}
	if (theme::menuItem(ICON_FLOPPY_DISK, "Project file", GUI::getShortcut("S")))
	{
		ProjectSaver::saveProject();
	}
	theme::endMenu();
}

static void drawHelpMenu()
{
	if (!theme::beginMenu("Help menu", 230.0f))
	{
		return;
	}
	if (theme::menuItem(ICON_HAND_WAVING, "Show me around"))
	{
		Tour::start();
	}
	if (theme::menuItem(ICON_KEYBOARD, "Shortcuts", "?"))
	{
		Dialogs::open(Dialogs::Kind::SHORTCUTS);
	}
	if (theme::menuItem(ICON_CODE, "Open GLSL code"))
	{
		OS::openFile(file_extension::GLSL, Inspector::openCode);
	}
	if (theme::menuItem(ICON_INFO, "About"))
	{
		Dialogs::open(Dialogs::Kind::ABOUT);
	}
	theme::endMenu();
}

void TopBar::draw(float p_width)
{
	bool l_hasLabel[PART_COUNT];
	std::fill(l_hasLabel, l_hasLabel + PART_COUNT, true);
	float l_leftWidth = 0.0f, l_rightWidth = 0.0f;
	const float l_nameWidth = theme::getTextSize(NAME, NAME_SIZE, true).x;
	for (int i = 0; i <= PART_COUNT; i++)
	{
		if (i > 0)
		{
			l_hasLabel[i - 1] = false;
		}
		l_leftWidth = LOGO_SIZE + (l_hasLabel[TITLE] ? 8.0f + l_nameWidth : 0.0f) + GROUP_GAP
			+ getWidth("New", l_hasLabel[FILES]) + getWidth("Open", l_hasLabel[FILES]) + getWidth("Save", l_hasLabel[FILES]) + getWidth("Examples", l_hasLabel[EXAMPLES]) + 3.0f * BUTTON_GAP
			+ GROUP_GAP + 2.0f * ICON_BUTTON_SIZE + BUTTON_GAP;
		l_rightWidth = getWidth("Surprise me", l_hasLabel[SURPRISE]) + getWidth("Export", l_hasLabel[EXPORT]) + getWidth("Share", l_hasLabel[SHARE])
			+ 2.0f * ICON_BUTTON_SIZE + 3.0f * BUTTON_GAP + GROUP_GAP;
		if (2.0f * MARGIN + l_leftWidth + l_rightWidth + GROUP_GAP <= p_width)
		{
			break;
		}
	}

	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(BUTTON_GAP, 0.0f));
	const ImVec2 l_corner = ImGui::GetWindowPos();
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	theme::drawLogo(l_drawList, l_corner + ImVec2(MARGIN + LOGO_SIZE * 0.5f, HEIGHT * 0.5f), LOGO_SIZE * 0.5f);
	float l_x = MARGIN + LOGO_SIZE;
	if (l_hasLabel[TITLE])
	{
		theme::drawText(l_drawList, l_corner + ImVec2(l_x + 8.0f, (HEIGHT - NAME_SIZE) * 0.5f - 1.0f), theme::TEXT, NAME, NAME_SIZE, true);
		l_x += 8.0f + l_nameWidth;
	}

	l_x += GROUP_GAP;
	startGroup(l_x, getWidth("New", l_hasLabel[FILES]) + getWidth("Open", l_hasLabel[FILES]) + getWidth("Save", l_hasLabel[FILES]) + getWidth("Examples", l_hasLabel[EXAMPLES]) + 3.0f * BUTTON_GAP + GROUP_GAP);
	if (drawButton(ICON_FILE_PLUS, "New", l_hasLabel[FILES], ""))
	{
		ProjectSaver::newProject();
	}
	ImGui::SameLine();
	if (drawButton(ICON_FOLDER_OPEN, "Open", l_hasLabel[FILES], "(" + GUI::getShortcut("O") + ")"))
	{
		ProjectSaver::openProject();
	}
	ImGui::SameLine();
	if (drawButton(ICON_BOOK_OPEN, "Examples", l_hasLabel[EXAMPLES], ""))
	{
		Dialogs::open(Dialogs::Kind::EXAMPLES);
	}
	ImGui::SameLine();
	if (drawButton(ICON_FLOPPY_DISK, "Save", l_hasLabel[FILES], "(" + GUI::getShortcut("S") + ")"))
	{
		ProjectSaver::saveProject();
	}

	startGroup(l_x, 0.0f);
	History* l_history = History::getSingleton();
	ImGui::BeginDisabled(!l_history->canUndo());
	if (theme::iconButton(ICON_ARROW_U_UP_LEFT, "Undo", false, GUI::getShortcut("Z"), ICON_BUTTON_SIZE))
	{
		l_history->undo();
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	ImGui::BeginDisabled(!l_history->canRedo());
	if (theme::iconButton(ICON_ARROW_U_UP_RIGHT, "Redo", false, GUI::getShortcut("Y"), ICON_BUTTON_SIZE))
	{
		l_history->redo();
	}
	ImGui::EndDisabled();

	l_x = p_width - MARGIN - l_rightWidth;
	startGroup(l_x, l_rightWidth);
	if (drawButton(ICON_DICE_FIVE, "Surprise me", l_hasLabel[SURPRISE], "Makes a new scene by chance.", theme::Look::NORMAL))
	{
		Surprise::makeScene();
		Tour::onSurprise();
	}
	ImGui::SameLine();
	if (theme::iconButton(ICON_SHUFFLE, "Remix this scene##Remix", false, "", ICON_BUTTON_SIZE))
	{
		Surprise::remixScene();
	}
	ImGui::SameLine(0.0f, GROUP_GAP);
	if (drawButton(ICON_EXPORT, "Export", l_hasLabel[EXPORT], ""))
	{
		ImGui::OpenPopup("Export menu");
	}
	ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 6.0f));
	drawExportMenu();
	ImGui::SameLine();
	if (drawButton(ICON_SHARE_NETWORK, "Share", l_hasLabel[SHARE], "", theme::Look::PRIMARY))
	{
		OS::shareScene(ShareLink::pack(ProjectSaver::save(true)));
		Tour::onShare();
	}
	ImGui::SameLine();
	if (theme::iconButton(ICON_QUESTION, "Help", false, "", ICON_BUTTON_SIZE))
	{
		ImGui::OpenPopup("Help menu");
	}
	ImGui::SetNextWindowPos(ImGui::GetItemRectMax() + ImVec2(0.0f, 6.0f), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
	drawHelpMenu();
	ImGui::PopStyleVar();
}

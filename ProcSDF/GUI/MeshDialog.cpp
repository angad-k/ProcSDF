#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/MeshDialog.h"
#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <string>
#include "ImGUI/imgui_internal.h"
#include "GUI/Field.h"
#include "GUI/GUI.h"
#include "GUI/ItemFinder.h"
#include "GUI/NodeActions.h"
#include "GUI/Theme.h"
#include "Rendering/MeshExporter.h"
#include "Scene/Extent.h"
#include "Scene/Scene.h"

static const char* const TITLE = "Save as 3D model";

struct FormatCard
{
	MeshSettings::Format m_format;
	const char* m_icon;
	const char* m_name;
	const char* m_file;
	const char* m_description;
};
static const FormatCard FORMATS[] = {
	{ MeshSettings::Format::STL, ICON_PRINTER, "3D printing", "STL file", "Everything becomes one solid piece without colors." },
	{ MeshSettings::Format::GLB, ICON_CUBE, "Blender and games", "GLB file", "Every object stays separate and keeps its material." },
};

enum class Step
{
	CHOOSING,
	WORKING,
	DONE,
	FAILED
};
static Step s_step = Step::CHOOSING;
static bool s_mustOpen = false;
static bool s_isOpen = false;
static MeshSettings s_settings;
// What the exporter said in the end.
static std::string s_message;

void MeshDialog::open()
{
	s_mustOpen = true;
}

bool MeshDialog::isWorking()
{
	return s_isOpen && s_step == Step::WORKING;
}

static void drawText(const std::string& p_text, ImU32 p_color = theme::QUIET)
{
	ImGui::PushStyleColor(ImGuiCol_Text, p_color);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextUnformatted(p_text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
}

static void drawTitle(const std::string& p_text)
{
	theme::pushFont(theme::Font::TITLE);
	drawText(p_text, theme::TEXT);
	theme::popFont();
}

// Whether the scene goes on forever in some direction. Nobody knows that about shapes with code of their own.
static bool isEndless()
{
	const ExtentMemory l_memory;
	bool l_isEndless[3] = {}, l_isUnknown[3] = {};
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (!l_node->is(NodeKind::OBJECT) || !l_node->m_inputs[0])
		{
			continue;
		}
		const Extent l_extent = getExtent(l_node);
		for (int i = 0; i < 3; i++)
		{
			l_isEndless[i] |= l_extent.isEndless(i);
			l_isUnknown[i] |= l_extent.m_min[i] <= -Extent::UNKNOWN || l_extent.m_max[i] >= Extent::UNKNOWN;
		}
	}
	for (int i = 0; i < 3; i++)
	{
		if (l_isEndless[i] && !l_isUnknown[i])
		{
			return true;
		}
	}
	return false;
}

static void drawFormats()
{
	const float l_gap = 8.0f;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImVec2 l_size((ImGui::GetContentRegionAvail().x - l_gap) * 0.5f, 104.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	for (int i = 0; i < IM_ARRAYSIZE(FORMATS); i++)
	{
		const FormatCard& l_format = FORMATS[i];
		const ImVec2 l_start = l_corner + ImVec2(i * (l_size.x + l_gap), 0.0f);
		ImGui::SetCursorScreenPos(l_start);
		if (ImGui::InvisibleButton(l_format.m_name, l_size))
		{
			s_settings.m_format = l_format.m_format;
		}
		const bool l_isChosen = s_settings.m_format == l_format.m_format;
		const ImGuiID l_ID = ImGui::GetItemID();
		const float l_hover = theme::animate(l_ID, ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
		const float l_choice = theme::animate(ImHashStr("chosen", 0, l_ID), l_isChosen ? 1.0f : 0.0f, l_isChosen ? 1.0f : 0.0f);
		l_drawList->AddRectFilled(l_start, l_start + l_size, ImGui::GetColorU32(theme::mix(theme::FIELD, theme::HOVER, l_hover)), theme::NODE_ROUNDING);
		l_drawList->AddRect(l_start + ImVec2(1.0f, 1.0f), l_start + l_size - ImVec2(1.0f, 1.0f), ImGui::GetColorU32(theme::fade(theme::PINK, l_choice)), theme::NODE_ROUNDING, 0, 2.0f);
		const float l_middle = l_start.x + l_size.x * 0.5f;
		theme::drawTextCentered(l_drawList, ImVec2(l_middle, l_start.y + 33.0f), theme::mix(theme::QUIET, theme::PINK, l_choice), l_format.m_icon, 38.0f);
		theme::drawTextCentered(l_drawList, ImVec2(l_middle, l_start.y + 67.0f), theme::TEXT, l_format.m_name, theme::TEXT_SIZE, true);
		theme::drawTextCentered(l_drawList, ImVec2(l_middle, l_start.y + 86.0f), theme::QUIET, l_format.m_file, 16.0f);
		ItemFinder::add(l_format.m_name, l_start, l_start + l_size);
	}
	ImGui::SetCursorScreenPos(l_corner + ImVec2(0.0f, l_size.y + l_gap));
}

static void drawSettings()
{
	drawFormats();
	// In the order of MeshSettings::Detail.
	static const char* const DETAILS[] = {
		"Quick and small, but round things get flat spots.",
		"Smooth enough for almost everything.",
		"Keeps small details, but takes longer.",
	};
	const int l_detail = theme::options("Detail", { "Rough", "Good", "Fine" }, (int)s_settings.m_detail);
	s_settings.m_detail = (MeshSettings::Detail)l_detail;
	if (s_settings.m_format == MeshSettings::Format::STL)
	{
		field::Format l_format;
		l_format.m_speed = 0.5f;
		l_format.m_min = 1.0f;
		l_format.m_max = 10000.0f;
		l_format.m_unit = " mm";
		l_format.m_canSlide = false;
		field::Options l_options;
		l_options.m_description = "How long the longest side of the print is.";
		field::number("Longest side", s_settings.m_size, l_format, l_options);
	}

	ImGui::Dummy(ImVec2(0.0f, 2.0f));
	for (const FormatCard& l_format : FORMATS)
	{
		if (l_format.m_format == s_settings.m_format)
		{
			drawText(l_format.m_description);
		}
	}
	drawText(DETAILS[l_detail]);
	if (Scene::getSingleton()->hasMotion())
	{
		drawText("What moves will stand still, the way it is right now.");
	}
	if (isEndless())
	{
		drawText("This scene goes on forever, so the model only gets the part around what the camera looks at.");
		ItemFinder::add("Endless note", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
	}
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	if (theme::button(ICON_CUBE "  Make 3D model", theme::Look::PRIMARY, -FLT_MIN))
	{
		// Whatever is said from now on is about this model.
		GUI::getSingleton()->clearNotification();
		MeshExporter::getSingleton()->start(s_settings);
		s_step = Step::WORKING;
	}
}

static void drawProgress()
{
	const float l_progress = MeshExporter::getSingleton()->getProgress();
	drawText("Turning the scene into triangles.");
	const ImVec2 l_corner = ImGui::GetCursorScreenPos() + ImVec2(0.0f, 4.0f), l_bar(ImGui::GetContentRegionAvail().x, 14.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_corner, l_corner + l_bar, ImGui::GetColorU32(theme::FIELD), l_bar.y * 0.5f);
	l_drawList->AddRectFilled(l_corner, l_corner + ImVec2(std::max(l_bar.x * l_progress, l_bar.y), l_bar.y), ImGui::GetColorU32(theme::PINK), l_bar.y * 0.5f);
	ItemFinder::add("Model progress", l_corner, l_corner + l_bar);
	ImGui::Dummy(ImVec2(0.0f, l_bar.y + 14.0f));
	char l_percent[16];
	snprintf(l_percent, sizeof(l_percent), "%d%%", (int)(l_progress * 100.0f));
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(l_percent);
	ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 100.0f);
	if (theme::button("Cancel", theme::Look::NORMAL, 100.0f))
	{
		MeshExporter::getSingleton()->cancel();
		s_step = Step::CHOOSING;
	}
}

static void drawResult()
{
	const bool l_isDone = s_step == Step::DONE;
	const float l_radius = 34.0f, l_scale = theme::spring(ImGui::GetID("result"), 1.0f, 0.2f);
	const ImVec2 l_middle = ImGui::GetCursorScreenPos() + ImVec2(l_radius, l_radius + 6.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddCircleFilled(l_middle, l_radius * l_scale, ImGui::GetColorU32(l_isDone ? theme::YELLOW : theme::RED));
	theme::drawTextCentered(l_drawList, l_middle, theme::INK, l_isDone ? ICON_CONFETTI : ICON_WARNING, 1.2f * l_radius * l_scale);
	ImGui::Dummy(ImVec2(0.0f, 2.0f * l_radius + 14.0f));
	drawTitle(l_isDone ? "Your model is ready" : "That didn't work");
#ifdef __EMSCRIPTEN__
	if (l_isDone)
	{
		drawText(std::string("Look for ") + (s_settings.m_format == MeshSettings::Format::STL ? "model.stl" : "model.glb") + " in your downloads.");
	}
#endif
	drawText(s_message);
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	if (l_isDone && theme::button("Done", theme::Look::PRIMARY, -FLT_MIN))
	{
		ImGui::CloseCurrentPopup();
	}
	else if (!l_isDone && theme::button("Back", theme::Look::NORMAL, -FLT_MIN))
	{
		s_step = Step::CHOOSING;
	}
}

// There is nothing to make a model of.
static void drawHint()
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	theme::drawTextCentered(ImGui::GetWindowDrawList(), l_corner + ImVec2(24.0f, 22.0f), theme::YELLOW, ICON_CUBE_TRANSPARENT, 44.0f);
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 64.0f);
	drawText("There is nothing in the picture yet. Add a shape, and then come back to save it as a 3D model.");
}

void MeshDialog::draw()
{
	if (s_mustOpen)
	{
		s_mustOpen = false;
		// It goes on while the dialog is closed.
		if (s_step != Step::WORKING)
		{
			s_step = Step::CHOOSING;
		}
		ImGui::OpenPopup(TITLE);
	}
	const bool l_isFinished = s_step == Step::WORKING && !MeshExporter::getSingleton()->isBusy();
	s_isOpen = theme::beginDialog(TITLE);
	if (!s_isOpen)
	{
		if (l_isFinished)
		{
			// The message appears on the picture instead.
			s_step = Step::CHOOSING;
		}
		return;
	}
	if (l_isFinished)
	{
		GUI* l_gui = GUI::getSingleton();
		s_message = l_gui->getNotification();
		s_step = l_gui->isNotificationError() ? Step::FAILED : Step::DONE;
		if (s_message.empty())
		{
			// Someone didn't want to save the file after all.
			s_step = Step::CHOOSING;
		}
		l_gui->clearNotification();
	}
	switch (s_step)
	{
	case Step::CHOOSING:
		if (NodeActions::findShown().empty())
		{
			drawHint();
		}
		else
		{
			drawSettings();
		}
		break;
	case Step::WORKING: drawProgress(); break;
	default: drawResult(); break;
	}
	theme::endDialog();
}

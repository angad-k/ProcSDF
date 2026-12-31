#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/Dialogs.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ImGUI/imgui_internal.h"
#include "Common/Examples.h"
#include "Common/gl.h"
#include "Common/History.h"
#include "Common/os.h"
#include "Common/ProjectSaver.h"
#include "Common/ShareLink.h"
#include "GUI/GUI.h"
#include "GUI/ItemFinder.h"
#include "GUI/NodePainter.h"
#include "GUI/PictureView.h"
#include "GUI/Theme.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"

static const char* const TITLES[] = { "", "Examples", "Export picture", "Shortcuts", "About ProcSDF" };

// The space around a card with an example, the space for its name, and the shape of its picture.
static const ImVec2 CARD_MARGIN(3.0f, 5.0f);
static const float CARD_NAME_HEIGHT = 38.0f;
static const float CARD_PICTURE_RATIO = 1.6f;

static Dialogs::Kind s_next = Dialogs::Kind::NONE;

void Dialogs::open(Kind p_kind)
{
	s_next = p_kind;
}

static void drawParagraph(const std::string& p_text, ImU32 p_color = theme::TEXT)
{
	ImGui::PushStyleColor(ImGuiCol_Text, p_color);
	ImGui::PushTextWrapPos(0.0f);
	ImGui::TextUnformatted(p_text.c_str());
	ImGui::PopTextWrapPos();
	ImGui::PopStyleColor();
}

// EXAMPLES

// A small drawing of the nodes, for as long as there is no picture.
struct Miniature
{
	struct Box
	{
		ImVec2 m_position;
		ImU32 m_color;
	};
	std::vector<Box> m_boxes;
	std::vector<std::pair<int, int>> m_wires;
	ImVec2 m_size = ImVec2(1.0f, 1.0f);

	explicit Miniature(const Example& p_example)
	{
		std::unique_ptr<Scene> l_scene;
		try
		{
			l_scene.reset(ProjectSaver::fromJson(ProjectSaver::parse(ShareLink::unpack(p_example.m_packedScene))));
		}
		catch (const std::exception&)
		{
			return;
		}
		ImRect l_bounds(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
		std::vector<const Node*> l_nodes(l_scene->m_nodes.begin(), l_scene->m_nodes.end());
		for (const Node* l_node : l_nodes)
		{
			l_bounds.Add(l_node->m_position);
			l_bounds.Add(l_node->m_position + ImVec2(NODE_WIDTH, NODE_HEIGHT));
		}
		m_size = l_bounds.GetSize();
		for (const Node* l_node : l_nodes)
		{
			for (const Node* l_input : l_node->m_inputs)
			{
				if (l_input)
				{
					m_wires.push_back({ (int)(std::find(l_nodes.begin(), l_nodes.end(), l_input) - l_nodes.begin()), (int)m_boxes.size() });
				}
			}
			m_boxes.push_back({ l_node->m_position - l_bounds.Min, theme::getColor(*l_node->m_type) });
		}
	}

	void draw(ImDrawList* p_drawList, const ImRect& p_place) const
	{
		const float l_scale = std::min({ (p_place.GetWidth() - 28.0f) / m_size.x, (p_place.GetHeight() - 28.0f) / m_size.y, 0.34f });
		const ImVec2 l_start = p_place.GetCenter() - m_size * (0.5f * l_scale), l_box = ImVec2(NODE_WIDTH, NODE_HEIGHT) * l_scale;
		for (const auto& l_wire : m_wires)
		{
			const ImVec2 l_from = l_start + m_boxes[l_wire.first].m_position * l_scale + ImVec2(l_box.x, l_box.y * 0.5f);
			const ImVec2 l_to = l_start + m_boxes[l_wire.second].m_position * l_scale + ImVec2(0.0f, l_box.y * 0.5f);
			const NodePainter::Curve l_curve(l_from, l_to, l_scale);
			p_drawList->AddBezierCubic(l_curve.m_points[0], l_curve.m_points[1], l_curve.m_points[2], l_curve.m_points[3],
				ImGui::GetColorU32(theme::fade(m_boxes[l_wire.first].m_color, 0.7f)), std::max(4.0f * l_scale, 1.0f), 12);
		}
		for (const Box& l_box2 : m_boxes)
		{
			const ImVec2 l_corner = l_start + l_box2.m_position * l_scale;
			p_drawList->AddRectFilled(l_corner, l_corner + l_box, ImGui::GetColorU32(l_box2.m_color), theme::NODE_ROUNDING * l_scale);
		}
	}
};

struct ExamplePicture
{
	Miniature m_miniature;
	GLuint m_texture = 0;
	bool m_isLoaded = false;

	explicit ExamplePicture(const Example& p_example) : m_miniature(p_example)
	{
	}

	void load(const Example& p_example)
	{
		if (m_isLoaded)
		{
			return;
		}
		if (m_texture == 0)
		{
			glGenTextures(1, &m_texture);
			glBindTexture(GL_TEXTURE_2D, m_texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		glBindTexture(GL_TEXTURE_2D, m_texture);
		m_isLoaded = OS::loadPicture(std::string("examples/") + p_example.m_file + ".jpg");
		glBindTexture(GL_TEXTURE_2D, 0);
	}
};

static bool drawExample(const Example& p_example, const ExamplePicture& p_picture, const ImVec2& p_size)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	const ImGuiID l_ID = l_window->GetID(p_example.m_name);
	const ImRect l_rect(l_window->DC.CursorPos, l_window->DC.CursorPos + p_size);
	ImGui::ItemSize(p_size);
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld);
	const float l_hover = theme::animate(l_ID, l_isHovered ? 1.0f : 0.0f, 0.0f);
	const float l_lift = theme::spring(ImHashStr("lift", 0, l_ID), l_isHeld ? -0.4f : l_isHovered ? 1.0f : 0.0f, 0.0f);
	// It fades in when it arrives, and is there right away when the gallery opens again.
	const float l_part = p_picture.m_isLoaded ? 1.0f : 0.0f;
	const float l_opacity = theme::animate(ImHashStr("picture", 0, l_ID), l_part, l_part, 8.0f);

	ImDrawList* l_drawList = l_window->DrawList;
	const ImVec2 l_up(0.0f, -3.0f * l_lift);
	const ImRect l_card(l_rect.Min + CARD_MARGIN + l_up, l_rect.Max - CARD_MARGIN + l_up);
	const ImRect l_picture(l_card.Min, ImVec2(l_card.Max.x, l_card.Max.y - CARD_NAME_HEIGHT));
	l_drawList->AddRectFilled(l_card.Min, l_card.Max, ImGui::GetColorU32(theme::mix(theme::FIELD, theme::HOVER, l_hover)), theme::NODE_ROUNDING);
	if (l_opacity < 1.0f)
	{
		l_drawList->AddRectFilled(l_picture.Min, l_picture.Max, ImGui::GetColorU32(theme::CANVAS), theme::NODE_ROUNDING, ImDrawFlags_RoundCornersTop);
		p_picture.m_miniature.draw(l_drawList, l_picture);
	}
	if (l_opacity > 0.0f)
	{
		l_drawList->AddImageRounded((ImTextureID)(intptr_t)p_picture.m_texture, l_picture.Min, l_picture.Max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
			ImGui::GetColorU32(theme::fade(IM_COL32_WHITE, l_opacity)), theme::NODE_ROUNDING, ImDrawFlags_RoundCornersTop);
	}
	if (l_hover > 0.0f)
	{
		l_drawList->AddRect(l_card.Min, l_card.Max, ImGui::GetColorU32(theme::fade(theme::PINK, l_hover)), theme::NODE_ROUNDING, 0, 2.0f);
	}
	theme::drawTextCentered(l_drawList, ImVec2(l_card.GetCenter().x, l_card.Max.y - CARD_NAME_HEIGHT * 0.5f), theme::mix(theme::QUIET, theme::TEXT, l_hover),
		theme::shorten(p_example.m_name, l_card.GetWidth() - 16.0f, theme::TEXT_SIZE, true), theme::TEXT_SIZE, true);
	ItemFinder::add(p_example.m_name, l_rect.Min, l_rect.Max);
	return l_isPressed;
}

static void drawExamples()
{
	const std::vector<Example>& l_examples = getExamples();
	static std::vector<ExamplePicture> s_pictures;
	if (s_pictures.empty())
	{
		for (const Example& l_example : l_examples)
		{
			s_pictures.emplace_back(l_example);
		}
	}

	// The space around the cards shouldn't make the gallery narrower than the title.
	const float l_width = ImGui::GetContentRegionAvail().x + 2.0f * CARD_MARGIN.x, l_space = ImGui::GetIO().DisplaySize.y - 130.0f;
	const int l_columns = std::max((int)(l_width / 200.0f), 1);
	const int l_rows = ((int)l_examples.size() + l_columns - 1) / l_columns;
	const auto l_getSize = [&](float p_width) {
		const float l_column = std::floor(p_width / l_columns);
		return ImVec2(l_column, std::floor((l_column - 2.0f * CARD_MARGIN.x) / CARD_PICTURE_RATIO) + CARD_NAME_HEIGHT + 2.0f * CARD_MARGIN.y);
	};
	ImVec2 l_size = l_getSize(l_width);
	if (l_rows * l_size.y > l_space)
	{
		l_size = l_getSize(l_width - ImGui::GetStyle().ScrollbarSize);
	}
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() - CARD_MARGIN.x);
	ImGui::BeginChild("Gallery", ImVec2(l_width, std::min(l_rows * l_size.y, l_space)));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
	for (size_t i = 0; i < l_examples.size(); i++)
	{
		if (i % l_columns != 0)
		{
			ImGui::SameLine();
		}
		s_pictures[i].load(l_examples[i]);
		if (drawExample(l_examples[i], s_pictures[i], l_size))
		{
			History::getSingleton()->openExample((int)i);
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::PopStyleVar();
	ImGui::EndChild();
}

// EXPORTING

struct PictureSize
{
	const char* m_name;
	int m_width;
	int m_height;
};

static bool drawPictureSize(const PictureSize& p_size, bool p_isChosen, const ImVec2& p_space)
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const bool l_isPressed = ImGui::InvisibleButton(p_size.m_name, p_space);
	const float l_hover = theme::animate(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
	const float l_choice = theme::animate(ImHashStr("chosen", 0, ImGui::GetItemID()), p_isChosen ? 1.0f : 0.0f, p_isChosen ? 1.0f : 0.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_corner, l_corner + p_space, ImGui::GetColorU32(theme::mix(theme::FIELD, theme::HOVER, l_hover)), theme::NODE_ROUNDING);
	l_drawList->AddRect(l_corner + ImVec2(1.0f, 1.0f), l_corner + p_space - ImVec2(1.0f, 1.0f), ImGui::GetColorU32(theme::fade(theme::PINK, l_choice)), theme::NODE_ROUNDING, 0, 2.0f);

	// The shape of the picture.
	const float l_scale = 38.0f / std::max(p_size.m_width, p_size.m_height);
	const ImVec2 l_middle = l_corner + ImVec2(38.0f, p_space.y * 0.5f), l_half = ImVec2((float)p_size.m_width, (float)p_size.m_height) * (0.5f * l_scale);
	l_drawList->AddRectFilled(l_middle - l_half, l_middle + l_half, ImGui::GetColorU32(theme::mix(theme::QUIET, theme::PINK, l_choice)), 4.0f);
	const ImVec2 l_text = l_corner + ImVec2(70.0f, p_space.y * 0.5f - 19.0f);
	theme::drawText(l_drawList, l_text, theme::TEXT, p_size.m_name, theme::TEXT_SIZE, true);
	theme::drawText(l_drawList, l_text + ImVec2(0.0f, 20.0f), theme::QUIET, std::to_string(p_size.m_width) + " \xc3\x97 " + std::to_string(p_size.m_height), 16.0f);
	return l_isPressed;
}

static void drawExportPicture()
{
	Renderer* l_renderer = Renderer::getSingleton();
	static int s_chosen = 0;
	static bool s_isExporting = false;
	// The size on the screen changes to the exported one while that is drawn, so it has to be remembered.
	static PictureSize s_sizes[] = { { "As on screen", 1, 1 }, { "Square", 1080, 1080 }, { "Full HD", 1920, 1080 }, { "4K", 3840, 2160 } };
	if (!s_isExporting)
	{
		s_sizes[0].m_width = PictureView::getWidth();
		s_sizes[0].m_height = PictureView::getHeight();
	}
	const PictureSize& l_size = s_sizes[s_chosen];

	if (s_isExporting)
	{
		if (!l_renderer->isExporting())
		{
			s_isExporting = false;
			ImGui::CloseCurrentPopup();
			return;
		}
		drawParagraph("Drawing it in its full size. Big pictures take a while.", theme::QUIET);
		const ImVec2 l_corner = ImGui::GetCursorScreenPos() + ImVec2(0.0f, 4.0f);
		const ImVec2 l_bar(ImGui::GetContentRegionAvail().x, 14.0f);
		const float l_progress = l_renderer->getExportProgress();
		ImDrawList* l_drawList = ImGui::GetWindowDrawList();
		l_drawList->AddRectFilled(l_corner, l_corner + l_bar, ImGui::GetColorU32(theme::FIELD), 7.0f);
		l_drawList->AddRectFilled(l_corner, l_corner + ImVec2(std::max(l_bar.x * l_progress, l_bar.y), l_bar.y), ImGui::GetColorU32(theme::PINK), 7.0f);
		ImGui::Dummy(ImVec2(0.0f, 28.0f));
		char l_percent[16];
		snprintf(l_percent, sizeof(l_percent), "%d%%", (int)(l_progress * 100.0f));
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(l_percent);
		ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 100.0f);
		if (theme::button("Cancel", theme::Look::NORMAL, 100.0f))
		{
			l_renderer->cancelExport();
			s_isExporting = false;
		}
		return;
	}

	const float l_gap = ImGui::GetStyle().ItemSpacing.x;
	const ImVec2 l_space((ImGui::GetContentRegionAvail().x - l_gap) * 0.5f, 66.0f);
	for (int i = 0; i < IM_ARRAYSIZE(s_sizes); i++)
	{
		if (i % 2 == 1)
		{
			ImGui::SameLine();
		}
		if (drawPictureSize(s_sizes[i], i == s_chosen, l_space))
		{
			s_chosen = i;
		}
	}
	ImGui::Dummy(ImVec2(0.0f, 2.0f));
	if (theme::button(ICON_DOWNLOAD_SIMPLE "  Save picture", theme::Look::PRIMARY, -FLT_MIN))
	{
		l_renderer->exportPicture(l_size.m_width, l_size.m_height);
		s_isExporting = l_renderer->isExporting();
		if (!s_isExporting)
		{
			// The picture says why.
			ImGui::CloseCurrentPopup();
		}
	}
}

// SHORTCUTS

static void drawShortcut(const char* p_what, const std::string& p_keys)
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const float l_width = ImGui::CalcItemWidth(), l_height = 30.0f;
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	theme::drawText(l_drawList, l_corner + ImVec2(0.0f, 5.0f), theme::TEXT, p_what);
	const ImVec2 l_textSize = theme::getTextSize(p_keys, 16.0f);
	const ImVec2 l_text(l_corner.x + l_width - l_textSize.x - 10.0f, l_corner.y + 7.0f);
	l_drawList->AddRectFilled(l_text - ImVec2(10.0f, 4.0f), l_text + l_textSize + ImVec2(10.0f, 5.0f), ImGui::GetColorU32(theme::FIELD), 8.0f);
	theme::drawText(l_drawList, l_text, theme::QUIET, p_keys, 16.0f);
	ImGui::Dummy(ImVec2(l_width, l_height));
}

static void drawShortcuts()
{
	const float l_gap = 36.0f;
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 2.0f));
	ImGui::PushItemWidth((ImGui::GetContentRegionAvail().x - l_gap) * 0.5f);
	ImGui::BeginGroup();
	theme::heading("Nodes");
	drawShortcut("Add one", "Tab or right click");
	drawShortcut("See everything", "F or double click");
	drawShortcut("Move the view", "Right button or Space");
	drawShortcut("Select more", "Shift");
	drawShortcut("Select all", GUI::getShortcut("A"));
	drawShortcut("Copy and paste", GUI::getShortcut("C") + ", " + GUI::getShortcut("V"));
	drawShortcut("Duplicate", GUI::getShortcut("D"));
	drawShortcut("Delete", "Del");
	ImGui::EndGroup();
	ImGui::SameLine(0.0f, l_gap);
	ImGui::BeginGroup();
	theme::heading("Picture");
	drawShortcut("Look around", "Drag");
	drawShortcut("Move sideways", "Right button or Shift");
	drawShortcut("Get closer", "Wheel");
	drawShortcut("Play and pause", "Space");
	ImGui::Dummy(ImVec2(0.0f, 6.0f));
	theme::heading("Everything");
	drawShortcut("Undo", GUI::getShortcut("Z"));
	drawShortcut("Redo", GUI::getShortcut("Y"));
	drawShortcut("Save", GUI::getShortcut("S"));
	drawShortcut("Open", GUI::getShortcut("O"));
	ImGui::EndGroup();
	ImGui::PopItemWidth();
	ImGui::PopStyleVar();
}

// ABOUT

static void drawAbout()
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const float l_logo = 64.0f;
	theme::drawLogo(ImGui::GetWindowDrawList(), l_corner + ImVec2(l_logo * 0.5f, l_logo * 0.5f), l_logo * 0.5f);
	ImGui::Dummy(ImVec2(l_logo, l_logo));
	ImGui::SameLine(0.0f, 16.0f);
	ImGui::BeginGroup();
	ImGui::Dummy(ImVec2(0.0f, 1.0f));
	drawParagraph("ProcSDF was made by", theme::QUIET);
	theme::pushFont(theme::Font::BOLD);
	drawParagraph("Angad Kambli, Ayush Gupta and Shubham Bansode");
	theme::popFont();
	ImGui::EndGroup();
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	drawParagraph("This started as a B.Tech Thesis project made by us. I have now added a lot more stuff to this. You can check out the report and the archived project here");
	ImGui::Dummy(ImVec2(0.0f, 2.0f));
	if (theme::button(ICON_BOOK_OPEN "  Report"))
	{
		OS::openLink("https://www.angadkambli.com/ProcSDF/");
	}
	ImGui::SameLine();
	if (theme::button(ICON_ARCHIVE_BOX "  Archived project"))
	{
		OS::openLink("https://sdf-archive.angadkambli.com");
	}
	ImGui::SameLine();
	if (theme::button(ICON_GITHUB_LOGO "  GitHub"))
	{
		OS::openLink("https://github.com/angad-k/ProcSDF");
	}
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	theme::pushFont(theme::Font::SMALL);
	drawParagraph("Fonts: Nunito, Baloo 2 and M PLUS Rounded 1c. Icons: Phosphor. Interface: Dear ImGui.", theme::QUIET);
	theme::popFont();
}

void Dialogs::draw()
{
	if (s_next != Kind::NONE)
	{
		ImGui::OpenPopup(TITLES[(int)s_next]);
		s_next = Kind::NONE;
	}
	const auto l_draw = [](Kind p_kind, float p_width, void (*p_content)()) {
		if (theme::beginDialog(TITLES[(int)p_kind], p_width))
		{
			p_content();
			theme::endDialog();
			return true;
		}
		return false;
	};
	l_draw(Kind::EXAMPLES, 940.0f, drawExamples);
	l_draw(Kind::SHORTCUTS, 760.0f, drawShortcuts);
	l_draw(Kind::ABOUT, 520.0f, drawAbout);
	l_draw(Kind::EXPORT_PICTURE, 460.0f, drawExportPicture);
}

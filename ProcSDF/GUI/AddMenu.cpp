#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/AddMenu.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "ImGUI/imgui_internal.h"
#include "GUI/CodeEditor.h"
#include "GUI/ItemFinder.h"
#include "GUI/Theme.h"
#include "Scene/Scene.h"

static const char* const MENU_ID = "Add a node";
static const float WIDTH = 500.0f;
// Everything fits into this without scrolling, if the window has room for it.
static const float HEIGHT = 800.0f;
static const int COLUMNS = 3;
static const float TILE_HEIGHT = 42.0f;
static const float RESULT_HEIGHT = 52.0f;

static bool s_mustOpen = false;
static bool s_isOpen = false;
static ImVec2 s_corner;
// What can be added, in the order of the groups.
static std::vector<NodeTypePointer> s_offered;
static char s_search[64] = "";
// The one that Enter adds, as an index into what is shown.
static int s_current = 0;
static bool s_mustScroll = false;

void AddMenu::open(const ImVec2& p_corner, bool p_needsInput, bool p_needsOutput)
{
	s_mustOpen = true;
	s_corner = p_corner;
	s_search[0] = 0;
	s_current = 0;
	s_mustScroll = true;

	s_offered = getNodeTypes();
	for (const auto& l_custom : Scene::getSingleton()->m_customNodes)
	{
		s_offered.push_back(makeCustomNodeType(l_custom.second));
	}
	s_offered.insert(s_offered.end(), CodeEditor::getTemplates().begin(), CodeEditor::getTemplates().end());
	s_offered.erase(std::remove_if(s_offered.begin(), s_offered.end(), [&](const NodeTypePointer& p_type) {
		return (p_needsInput && p_type->m_inputs.empty()) || (p_needsOutput && p_type->m_kind == NodeKind::OBJECT);
	}), s_offered.end());
	// Types of the same group stay together, also when they were defined at different places.
	std::vector<std::string> l_groups;
	for (const NodeTypePointer& l_type : s_offered)
	{
		if (std::find(l_groups.begin(), l_groups.end(), l_type->m_group) == l_groups.end())
		{
			l_groups.push_back(l_type->m_group);
		}
	}
	const auto l_getGroup = [&](const NodeTypePointer& p_type) { return std::find(l_groups.begin(), l_groups.end(), p_type->m_group); };
	std::stable_sort(s_offered.begin(), s_offered.end(), [&](const NodeTypePointer& p_first, const NodeTypePointer& p_second) { return l_getGroup(p_first) < l_getGroup(p_second); });
}

bool AddMenu::isOpen()
{
	return s_isOpen || s_mustOpen;
}

// SEARCHING

static std::string toLower(std::string p_text)
{
	std::transform(p_text.begin(), p_text.end(), p_text.begin(), [](unsigned char p_character) { return (char)std::tolower(p_character); });
	return p_text;
}

// How well a word fits. 0 is best, and -1 means not at all.
static int getRank(const NodeType& p_type, const std::string& p_word)
{
	const std::string l_label = " " + toLower(p_type.m_label), l_keywords = " " + toLower(p_type.m_keywords);
	const std::string l_others = toLower(p_type.m_description + " " + p_type.m_group);
	const std::string l_start = " " + p_word;
	return l_label.rfind(l_start, 0) == 0 ? 0
		: l_label.find(l_start) != std::string::npos ? 1
		: l_keywords.find(l_start) != std::string::npos ? 2
		: l_label.find(p_word) != std::string::npos ? 3
		: l_keywords.find(p_word) != std::string::npos ? 4
		: l_others.find(p_word) != std::string::npos ? 5 : -1;
}

static std::vector<NodeTypePointer> search(const std::string& p_text)
{
	std::vector<std::pair<int, NodeTypePointer>> l_found;
	for (const NodeTypePointer& l_type : s_offered)
	{
		std::istringstream l_words(toLower(p_text));
		std::string l_word;
		int l_worst = 0;
		while (l_worst >= 0 && l_words >> l_word)
		{
			const int l_rank = getRank(*l_type, l_word);
			l_worst = l_rank < 0 ? -1 : std::max(l_worst, l_rank);
		}
		if (l_worst >= 0)
		{
			l_found.push_back({ l_worst, l_type });
		}
	}
	std::stable_sort(l_found.begin(), l_found.end(), [](const auto& p_first, const auto& p_second) { return p_first.first < p_second.first; });
	std::vector<NodeTypePointer> l_types;
	for (const auto& l_entry : l_found)
	{
		l_types.push_back(l_entry.second);
	}
	return l_types;
}

// DRAWING

// Only the name, or also the description below it.
static bool drawChoice(const NodeType& p_type, const ImRect& p_rect, bool p_isCurrent, bool p_hasDescription)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	const ImGuiID l_ID = l_window->GetID(p_type.m_name.c_str());
	if (!ImGui::ItemAdd(p_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(p_rect, l_ID, &l_isHovered, &l_isHeld, ImGuiButtonFlags_NoHoldingActiveId);
	const float l_state = theme::animate(l_ID, p_isCurrent ? 1.0f : 0.0f, 0.0f, 30.0f);

	ImDrawList* l_drawList = l_window->DrawList;
	const float l_middle = p_rect.GetCenter().y, l_radius = (p_hasDescription ? 17.0f : 15.0f) + l_state;
	const ImU32 l_color = theme::getColor(p_type);
	const ImVec2 l_iconMiddle(p_rect.Min.x + 25.0f, l_middle);
	l_drawList->AddRectFilled(p_rect.Min, p_rect.Max, ImGui::GetColorU32(theme::fade(theme::HOVER, l_state)), theme::FIELD_ROUNDING + 2.0f);
	l_drawList->AddCircleFilled(l_iconMiddle, l_radius, ImGui::GetColorU32(l_color));
	theme::drawTextCentered(l_drawList, l_iconMiddle, theme::INK, theme::getIcon(p_type), l_radius * 1.3f);

	const float l_left = p_rect.Min.x + 50.0f, l_width = p_rect.Max.x - l_left - 6.0f;
	const std::string l_name = theme::shorten(p_type.m_label, l_width, theme::TEXT_SIZE, p_hasDescription);
	theme::drawText(l_drawList, ImVec2(l_left, l_middle - (p_hasDescription ? 19.0f : theme::TEXT_SIZE * 0.5f)), theme::TEXT, l_name, theme::TEXT_SIZE, p_hasDescription);
	if (p_hasDescription)
	{
		theme::drawText(l_drawList, ImVec2(l_left, l_middle + 1.0f), theme::QUIET, theme::shorten(p_type.m_description, l_width, 16.0f), 16.0f);
	}
	ItemFinder::add(p_type.m_label + "##add " + p_type.m_label, p_rect.Min, p_rect.Max);
	return l_isPressed;
}

// Arrow keys go to the closest one in their direction.
static int findNeighbor(const std::vector<ImRect>& p_places, int p_current, const ImVec2& p_direction)
{
	int l_best = p_current;
	float l_bestDistance = FLT_MAX;
	for (int i = 0; i < (int)p_places.size(); i++)
	{
		const ImVec2 l_way = p_places[i].GetCenter() - p_places[p_current].GetCenter();
		const float l_ahead = l_way.x * p_direction.x + l_way.y * p_direction.y;
		const float l_aside = std::fabs(l_way.x * p_direction.y) + std::fabs(l_way.y * p_direction.x);
		// The next row matters more than the same column, but left and right stay in their row.
		const float l_distance = p_direction.x != 0.0f ? l_ahead + l_aside * 1000.0f : l_ahead * 1000.0f + l_aside;
		if (l_ahead > 1.0f && l_distance < l_bestDistance && (p_direction.x == 0.0f || l_aside < 1.0f))
		{
			l_best = i;
			l_bestDistance = l_distance;
		}
	}
	return l_best;
}

static void drawSearchField()
{
	// People can type right away, also after they clicked somewhere else in the menu.
	if (ImGui::IsWindowAppearing() || (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !ImGui::IsAnyItemActive() && !ImGui::IsAnyMouseDown()))
	{
		ImGui::SetKeyboardFocusHere();
	}
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(38.0f, 10.0f));
	ImGui::SetNextItemWidth(-FLT_MIN);
	if (ImGui::InputTextWithHint("##Search", "Search", s_search, sizeof(s_search)))
	{
		s_current = 0;
		s_mustScroll = true;
	}
	ImGui::PopStyleVar();
	theme::drawTextCentered(ImGui::GetWindowDrawList(), l_corner + ImVec2(21.0f, ImGui::GetItemRectSize().y * 0.5f), theme::QUIET, ICON_MAGNIFYING_GLASS);
	ItemFinder::add("Search", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
}

NodeTypePointer AddMenu::draw()
{
	if (s_mustOpen)
	{
		ImGui::OpenPopup(MENU_ID);
		s_mustOpen = false;
	}
	const ImVec2 l_screen = ImGui::GetIO().DisplaySize;
	const ImVec2 l_size(std::min(WIDTH, l_screen.x - 20.0f), std::min(HEIGHT, l_screen.y - 20.0f));
	ImGui::SetNextWindowPos(ImMax(ImMin(s_corner, l_screen - l_size - ImVec2(10.0f, 10.0f)), ImVec2(10.0f, 10.0f)));
	s_isOpen = theme::beginMenu(MENU_ID, l_size.x);
	if (!s_isOpen)
	{
		return nullptr;
	}

	drawSearchField();
	ImGui::Dummy(ImVec2(0.0f, 4.0f));
	const bool l_isSearching = s_search[0] != 0;
	const std::vector<NodeTypePointer> l_types = l_isSearching ? search(s_search) : s_offered;
	s_current = std::max(std::min(s_current, (int)l_types.size() - 1), 0);

	// Where everything goes, relative to the first one.
	const float l_width = ImGui::GetContentRegionAvail().x;
	const int l_columns = l_isSearching ? 1 : COLUMNS;
	const ImVec2 l_tile(l_width / l_columns, l_isSearching ? RESULT_HEIGHT : TILE_HEIGHT);
	std::vector<ImRect> l_places;
	std::vector<std::pair<ImVec2, std::string>> l_headings;
	ImVec2 l_position(0.0f, 0.0f);
	int l_column = 0;
	for (size_t i = 0; i < l_types.size(); i++)
	{
		if (!l_isSearching && (i == 0 || l_types[i]->m_group != l_types[i - 1]->m_group))
		{
			l_position = ImVec2(0.0f, l_position.y + (l_column > 0 ? l_tile.y : 0.0f) + (i > 0 ? 8.0f : 0.0f));
			l_column = 0;
			l_headings.push_back({ l_position, l_types[i]->m_group });
			l_position.y += 26.0f;
		}
		else if (l_column == l_columns)
		{
			l_position = ImVec2(0.0f, l_position.y + l_tile.y);
			l_column = 0;
		}
		l_places.push_back(ImRect(l_position, l_position + l_tile - ImVec2(2.0f, 2.0f)));
		l_position.x += l_tile.x;
		l_column++;
	}

	NodeTypePointer l_chosen;
	const float l_footer = l_isSearching ? 0.0f : 50.0f;
	const float l_content = l_types.empty() ? 90.0f : l_position.y + l_tile.y;
	const float l_height = std::min(l_content, l_size.y - ImGui::GetCursorPosY() - l_footer - 8.0f);
	ImGui::BeginChild("Choices", ImVec2(0.0f, theme::animate(ImGui::GetID("height"), l_height, l_height, 24.0f)));
	const ImVec2 l_start = ImGui::GetCursorScreenPos();
	for (ImRect& l_place : l_places)
	{
		l_place.Translate(l_start);
	}
	for (const auto& l_heading : l_headings)
	{
		theme::drawText(ImGui::GetWindowDrawList(), l_start + l_heading.first + ImVec2(10.0f, 3.0f), theme::QUIET, l_heading.second, theme::TEXT_SIZE, true);
	}
	if (l_types.empty())
	{
		theme::drawTextCentered(ImGui::GetWindowDrawList(), l_start + ImVec2(l_width * 0.5f, 42.0f), theme::QUIET, "Nothing fits that. Try words like ring, twist or melt.");
	}
	else
	{
		const int l_last = s_current;
		// Left and right move the text cursor while there is some text.
		const ImVec2 l_direction(l_isSearching ? 0.0f : (float)ImGui::IsKeyPressed(ImGuiKey_RightArrow) - (float)ImGui::IsKeyPressed(ImGuiKey_LeftArrow),
			(float)ImGui::IsKeyPressed(ImGuiKey_DownArrow) - (float)ImGui::IsKeyPressed(ImGuiKey_UpArrow));
		if (l_direction.x != 0.0f || l_direction.y != 0.0f)
		{
			s_current = findNeighbor(l_places, s_current, l_direction.y != 0.0f ? ImVec2(0.0f, l_direction.y) : l_direction);
		}
		s_mustScroll |= s_current != l_last;
		if (s_mustScroll)
		{
			// The first ones also show their heading.
			const float l_top = l_places[s_current].Min.y - l_start.y, l_view = ImGui::GetWindowHeight();
			ImGui::SetScrollY(ImClamp(ImGui::GetScrollY(), l_top + l_tile.y - l_view + 4.0f, std::max(l_top - (s_current < l_columns ? 40.0f : 4.0f), 0.0f)));
			s_mustScroll = false;
		}
		for (size_t i = 0; i < l_types.size(); i++)
		{
			if (drawChoice(*l_types[i], l_places[i], (int)i == s_current, l_isSearching))
			{
				l_chosen = l_types[i];
			}
			// A mouse that only rests somewhere doesn't fight against the arrow keys.
			if (ImGui::IsItemHovered() && (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f))
			{
				s_current = (int)i;
			}
		}
		if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
		{
			l_chosen = l_types[s_current];
		}
	}
	ImGui::SetCursorScreenPos(l_start);
	ImGui::Dummy(ImVec2(l_width, l_content));
	ImGui::EndChild();

	if (!l_isSearching && !l_types.empty())
	{
		const NodeType& l_type = *l_types[s_current];
		const ImVec2 l_place = ImGui::GetCursorScreenPos() + ImVec2(0.0f, 6.0f);
		ImDrawList* l_drawList = ImGui::GetWindowDrawList();
		const ImU32 l_color = ImGui::GetColorU32(theme::fade(theme::TEXT, 0.08f));
		l_drawList->AddLine(l_place + ImVec2(6.0f, 0.0f), l_place + ImVec2(ImGui::GetContentRegionAvail().x - 6.0f, 0.0f), l_color);
		theme::drawText(l_drawList, l_place + ImVec2(10.0f, 12.0f), theme::QUIET, theme::shorten(l_type.m_description, ImGui::GetContentRegionAvail().x - 20.0f));
		ImGui::Dummy(ImVec2(0.0f, l_footer - 8.0f));
	}
	if (l_chosen)
	{
		ImGui::CloseCurrentPopup();
	}
	theme::endMenu();
	return l_chosen;
}

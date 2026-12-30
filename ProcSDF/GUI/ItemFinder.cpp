#include "GUI/ItemFinder.h"
#include <cstdio>
#include <vector>
#include "ImGUI/imgui_internal.h"

struct Item
{
	std::string m_label;
	ImRect m_rect;
};

// Nothing gets written down until a test asks for something, or while nobody else watches.
static bool s_hasTest = false;
static bool s_isWatched = false;
static bool s_isActive = false;
static std::vector<Item> s_items;
static ImGuiID s_lastID = 0;
static ImRect s_lastRect;

// Icons are special characters in front of the text.
static std::string withoutIcon(const std::string& p_label)
{
	const bool l_hasIcon = p_label.size() > 3 && ((unsigned char)p_label[0] == 0xEE || (unsigned char)p_label[0] == 0xEF);
	const size_t l_start = l_hasIcon ? p_label.find_first_not_of(' ', 3) : 0;
	return l_start == std::string::npos ? "" : p_label.substr(l_start);
}

static bool isLabel(const std::string& p_whole, const std::string& p_wanted)
{
	const size_t l_hashes = p_whole.find("##");
	const std::string l_visible = p_whole.substr(0, l_hashes);
	const std::string l_hidden = l_hashes == std::string::npos ? "" : p_whole.substr(p_whole.find_first_not_of('#', l_hashes) == std::string::npos
		? p_whole.size() : p_whole.find_first_not_of('#', l_hashes));
	return p_whole == p_wanted || l_visible == p_wanted || withoutIcon(l_visible) == p_wanted || (!l_hidden.empty() && l_hidden == p_wanted);
}

void ItemFinder::startFrame()
{
	s_items.clear();
	s_isActive = s_hasTest || s_isWatched;
	s_isWatched = false;
	ImGui::GetCurrentContext()->TestEngineHookItems = s_isActive;
}

void ItemFinder::add(const std::string& p_label, const ImVec2& p_min, const ImVec2& p_max)
{
	if (!s_isActive || p_label.empty())
	{
		return;
	}
	// Only the part that isn't scrolled away.
	ImRect l_rect(p_min, p_max);
	l_rect.ClipWith(ImGui::GetCurrentWindow()->ClipRect);
	if (l_rect.GetWidth() > 1.0f && l_rect.GetHeight() > 1.0f)
	{
		s_items.push_back({ p_label, l_rect });
	}
}

std::string ItemFinder::find(const std::string& p_label)
{
	s_hasTest = true;
	std::string l_found;
	for (const Item& l_item : s_items)
	{
		if (isLabel(l_item.m_label, p_label))
		{
			char l_text[160];
			snprintf(l_text, sizeof(l_text), "%s{\"x\":%.1f,\"y\":%.1f,\"width\":%.1f,\"height\":%.1f}", l_found.empty() ? "" : ",",
				l_item.m_rect.Min.x, l_item.m_rect.Min.y, l_item.m_rect.GetWidth(), l_item.m_rect.GetHeight());
			l_found += l_text;
		}
	}
	return "[" + l_found + "]";
}

std::string ItemFinder::list()
{
	s_hasTest = true;
	std::string l_labels;
	for (const Item& l_item : s_items)
	{
		l_labels += withoutIcon(l_item.m_label) + "\n";
	}
	return l_labels;
}

void ItemFinder::keepWatching()
{
	s_isWatched = true;
}

bool ItemFinder::findArea(const std::string& p_label, ImVec2& p_min, ImVec2& p_max)
{
	for (const Item& l_item : s_items)
	{
		if (isLabel(l_item.m_label, p_label))
		{
			p_min = l_item.m_rect.Min;
			p_max = l_item.m_rect.Max;
			return true;
		}
	}
	return false;
}

// ImGui calls these for every widget, because of IMGUI_ENABLE_TEST_ENGINE in imconfig.h.

void ImGuiTestEngineHook_ItemAdd(ImGuiContext*, const ImRect& p_rect, ImGuiID p_ID)
{
	s_lastID = p_ID;
	s_lastRect = p_rect;
}

void ImGuiTestEngineHook_ItemInfo(ImGuiContext* p_context, ImGuiID p_ID, const char* p_label, ImGuiItemStatusFlags)
{
	const ImRect& l_rect = p_ID == s_lastID ? s_lastRect : p_context->LastItemData.Rect;
	ItemFinder::add(p_label ? p_label : "", l_rect.Min, l_rect.Max);
}

void ImGuiTestEngineHook_Log(ImGuiContext*, const char*, ...) {}

const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*, ImGuiID)
{
	return nullptr;
}

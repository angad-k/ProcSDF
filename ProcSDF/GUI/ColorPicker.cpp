#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/ColorPicker.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "ImGUI/imgui_internal.h"
#include "Common/Palette.h"
#include "GUI/ItemFinder.h"
#include "GUI/Theme.h"

static const float SWATCH_SIZE = 26.0f;
static const float SWATCH_GAP = 6.0f;
static const float WIDTH = Palette::COLUMNS * (SWATCH_SIZE + SWATCH_GAP) - SWATCH_GAP;
static const float SHADES_HEIGHT = 124.0f;
static const float HUES_HEIGHT = 16.0f;
static const float HANDLE_RADIUS = 8.0f;

// The color in the terms that people pick it in. Black and gray don't have all of them, so this also remembers what they
// were before.
struct Shade
{
	float m_hue = 0.0f;
	float m_saturation = 0.0f;
	float m_brightness = 0.0f;
	// Which color it belongs to.
	float m_color[3] = { -1.0f, -1.0f, -1.0f };
};
static Shade s_shade;
static char s_code[8] = "";

ImU32 ColorPicker::toColor(const float* p_color)
{
	return ImGui::ColorConvertFloat4ToU32(ImVec4(ImSaturate(p_color[0]), ImSaturate(p_color[1]), ImSaturate(p_color[2]), 1.0f));
}

static ImU32 fromHue(float p_hue)
{
	return ImColor::HSV(p_hue, 1.0f, 1.0f);
}

static unsigned int toHex(const float* p_color)
{
	unsigned int l_hex = 0;
	for (int i = 0; i < 3; i++)
	{
		l_hex = l_hex * 256 + (unsigned int)std::lround(ImSaturate(p_color[i]) * 255.0f);
	}
	return l_hex;
}

static void setHex(float* p_color, unsigned int p_hex)
{
	for (int i = 0; i < 3; i++)
	{
		p_color[i] = Palette::getChannel(p_hex, i);
	}
}

// Someone may have picked this color somewhere else, or a while ago.
static void updateShade(const float* p_color)
{
	if (std::equal(p_color, p_color + 3, s_shade.m_color))
	{
		return;
	}
	float l_hue, l_saturation, l_brightness;
	ImGui::ColorConvertRGBtoHSV(p_color[0], p_color[1], p_color[2], l_hue, l_saturation, l_brightness);
	s_shade.m_brightness = l_brightness;
	if (l_brightness > 0.0f)
	{
		s_shade.m_saturation = l_saturation;
	}
	if (l_brightness > 0.0f && l_saturation > 0.0f)
	{
		s_shade.m_hue = l_hue;
	}
	std::copy(p_color, p_color + 3, s_shade.m_color);
}

static void useShade(float* p_color)
{
	ImGui::ColorConvertHSVtoRGB(s_shade.m_hue, s_shade.m_saturation, s_shade.m_brightness, p_color[0], p_color[1], p_color[2]);
	// The code can't show anything between these, so it would be another color for someone who copies it.
	setHex(p_color, toHex(p_color));
	std::copy(p_color, p_color + 3, s_shade.m_color);
}

static bool drawSwatch(const ImVec2& p_corner, unsigned int p_hex, bool p_isCurrent)
{
	char l_name[8];
	snprintf(l_name, sizeof(l_name), "#%06X", p_hex);
	const ImGuiID l_ID = ImGui::GetID(l_name);
	const ImRect l_rect(p_corner, p_corner + ImVec2(SWATCH_SIZE, SWATCH_SIZE));
	// The gaps belong to the swatches too, so that every click hits one.
	const ImVec2 l_gap(SWATCH_GAP * 0.5f, SWATCH_GAP * 0.5f);
	if (!ImGui::ItemAdd(ImRect(l_rect.Min - l_gap, l_rect.Max + l_gap), l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(ImRect(l_rect.Min - l_gap, l_rect.Max + l_gap), l_ID, &l_isHovered, &l_isHeld);
	const float l_grow = theme::spring(l_ID, l_isHeld ? -1.5f : l_isHovered ? 2.0f : 0.0f, 0.0f);
	const ImVec2 l_growth(l_grow, l_grow);
	const float l_rounding = 8.0f + l_grow;
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_rect.Min - l_growth, l_rect.Max + l_growth, ImGui::GetColorU32(theme::rgb(p_hex)), l_rounding);
	if (p_isCurrent)
	{
		l_drawList->AddRect(l_rect.Min - l_growth - ImVec2(1.0f, 1.0f), l_rect.Max + l_growth + ImVec2(1.0f, 1.0f), ImGui::GetColorU32(theme::PANEL), l_rounding + 1.0f, 0, 5.0f);
		l_drawList->AddRect(l_rect.Min - l_growth - ImVec2(1.5f, 1.5f), l_rect.Max + l_growth + ImVec2(1.5f, 1.5f), ImGui::GetColorU32(theme::TEXT), l_rounding + 1.5f, 0, 2.0f);
	}
	else
	{
		// Dark colors would melt into the card without it.
		l_drawList->AddRect(l_rect.Min - l_growth, l_rect.Max + l_growth, ImGui::GetColorU32(theme::fade(theme::TEXT, 0.1f)), l_rounding);
	}
	ItemFinder::add(l_name, l_rect.Min, l_rect.Max);
	return l_isPressed;
}

static bool drawPalette(float* p_color)
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const unsigned int l_current = toHex(p_color);
	bool l_hasChanged = false;
	for (int l_row = 0; l_row < Palette::ROWS; l_row++)
	{
		for (int l_column = 0; l_column < Palette::COLUMNS; l_column++)
		{
			const unsigned int l_hex = Palette::COLORS[l_row][l_column];
			if (drawSwatch(l_corner + ImVec2((float)l_column, (float)l_row) * (SWATCH_SIZE + SWATCH_GAP), l_hex, l_hex == l_current))
			{
				setHex(p_color, l_hex);
				l_hasChanged = true;
			}
		}
	}
	ImGui::SetCursorScreenPos(l_corner);
	ImGui::Dummy(ImVec2(WIDTH, Palette::ROWS * (SWATCH_SIZE + SWATCH_GAP) - SWATCH_GAP));
	return l_hasChanged;
}

static void drawHandle(ImDrawList* p_drawList, const ImVec2& p_middle, ImU32 p_color)
{
	p_drawList->AddCircleFilled(p_middle, HANDLE_RADIUS + 1.0f, ImGui::GetColorU32(theme::fade(theme::BACKGROUND, 0.35f)));
	p_drawList->AddCircleFilled(p_middle, HANDLE_RADIUS, ImGui::GetColorU32(IM_COL32_WHITE));
	p_drawList->AddCircleFilled(p_middle, HANDLE_RADIUS - 2.5f, ImGui::GetColorU32(p_color));
}

// An area that people can drag something around in. Returns whether they are doing that, and where the mouse is in it.
static bool dragInside(const char* p_name, const ImRect& p_rect, ImVec2& p_position)
{
	const ImGuiID l_ID = ImGui::GetID(p_name);
	ImGui::ItemSize(p_rect.GetSize());
	if (!ImGui::ItemAdd(p_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	ImGui::ButtonBehavior(p_rect, l_ID, &l_isHovered, &l_isHeld);
	ItemFinder::add(p_name, p_rect.Min, p_rect.Max);
	// The mouse has no position for a moment when it leaves the window.
	if (!l_isHeld || !ImGui::IsMousePosValid())
	{
		return false;
	}
	p_position = (ImGui::GetIO().MousePos - p_rect.Min) / p_rect.GetSize();
	p_position = ImVec2(ImSaturate(p_position.x), ImSaturate(p_position.y));
	return true;
}

// All shades of a hue: more colorful to the right, and darker further down.
static bool drawShades()
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImRect l_rect(l_corner, l_corner + ImVec2(WIDTH, SHADES_HEIGHT));
	ImVec2 l_position;
	const bool l_hasChanged = dragInside("Shades", l_rect, l_position);
	if (l_hasChanged)
	{
		s_shade.m_saturation = l_position.x;
		s_shade.m_brightness = 1.0f - l_position.y;
	}

	// ImGui can't draw round corners and a gradient at once, so this changes the colors of the corners afterwards.
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImU32 l_hue = fromHue(s_shade.m_hue);
	for (const bool l_isDark : { false, true })
	{
		const int l_start = l_drawList->VtxBuffer.Size;
		l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(IM_COL32_WHITE), theme::FIELD_ROUNDING);
		for (int i = l_start; i < l_drawList->VtxBuffer.Size; i++)
		{
			ImDrawVert& l_vertex = l_drawList->VtxBuffer[i];
			const ImVec2 l_part = (l_vertex.pos - l_rect.Min) / l_rect.GetSize();
			const float l_opacity = (float)(l_vertex.col >> IM_COL32_A_SHIFT) / 255.0f;
			l_vertex.col = l_isDark ? theme::fade(IM_COL32_BLACK, l_opacity * ImSaturate(l_part.y)) : theme::fade(theme::mix(IM_COL32_WHITE, l_hue, ImSaturate(l_part.x)), l_opacity);
		}
	}
	return l_hasChanged;
}

static bool drawHues()
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImRect l_rect(l_corner, l_corner + ImVec2(WIDTH, HUES_HEIGHT));
	// The handle doesn't go over the round ends.
	const float l_start = l_rect.Min.x + HANDLE_RADIUS, l_width = l_rect.GetWidth() - 2.0f * HANDLE_RADIUS;
	ImVec2 l_position;
	const bool l_hasChanged = dragInside("Hues", l_rect, l_position);
	if (l_hasChanged)
	{
		// The end would be the same red as the start.
		s_shade.m_hue = std::min(ImSaturate((l_rect.Min.x + l_position.x * l_rect.GetWidth() - l_start) / l_width), 0.9999f);
	}
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const ImU32 l_red = ImGui::GetColorU32(fromHue(0.0f));
	l_drawList->AddRectFilled(l_rect.Min, ImVec2(l_start, l_rect.Max.y), l_red, HANDLE_RADIUS, ImDrawFlags_RoundCornersLeft);
	l_drawList->AddRectFilled(ImVec2(l_start + l_width, l_rect.Min.y), l_rect.Max, l_red, HANDLE_RADIUS, ImDrawFlags_RoundCornersRight);
	const int l_parts = 6;
	for (int i = 0; i < l_parts; i++)
	{
		const ImU32 l_from = ImGui::GetColorU32(fromHue((float)i / l_parts)), l_to = ImGui::GetColorU32(fromHue((float)(i + 1) / l_parts));
		l_drawList->AddRectFilledMultiColor(ImVec2(l_start + l_width * i / l_parts, l_rect.Min.y), ImVec2(l_start + l_width * (i + 1) / l_parts, l_rect.Max.y), l_from, l_to, l_to, l_from);
	}
	return l_hasChanged;
}

static int onCodeTyped(ImGuiInputTextCallbackData* p_data)
{
	const bool l_isCode = p_data->EventChar == '#' || (p_data->EventChar < 128 && std::isxdigit((int)p_data->EventChar));
	return l_isCode ? 0 : 1;
}

// Pages about design call it that too, and it can be copied from there.
static bool drawCode(float* p_color)
{
	const char* const l_ID = "##Color code";
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_corner, l_corner + ImVec2(WIDTH, theme::ROW_SIZE), ImGui::GetColorU32(theme::FIELD), theme::FIELD_ROUNDING);
	theme::drawText(l_drawList, l_corner + ImVec2(10.0f, (theme::ROW_SIZE - theme::TEXT_SIZE) * 0.5f), theme::QUIET, "Color code");

	if (ImGui::GetActiveID() != ImGui::GetID(l_ID))
	{
		snprintf(s_code, sizeof(s_code), "#%06X", toHex(p_color));
	}
	const float l_width = 96.0f;
	ImGui::SetCursorScreenPos(l_corner + ImVec2(WIDTH - l_width - 4.0f, 4.0f));
	ImGui::SetNextItemWidth(l_width);
	ImGui::PushStyleColor(ImGuiCol_FrameBg, theme::BACKGROUND);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, theme::FIELD_ROUNDING - 3.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, (theme::ROW_SIZE - 8.0f - theme::TEXT_SIZE) * 0.5f));
	const bool l_isEdited = ImGui::InputText(l_ID, s_code, sizeof(s_code), ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CallbackCharFilter, onCodeTyped);
	ItemFinder::add("Color code", ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor();
	ImGui::SetCursorScreenPos(l_corner);
	ImGui::Dummy(ImVec2(WIDTH, theme::ROW_SIZE));

	const std::string l_digits = s_code[0] == '#' ? s_code + 1 : s_code;
	if (!l_isEdited || l_digits.size() != 6 || l_digits.find('#') != std::string::npos)
	{
		return false;
	}
	setHex(p_color, (unsigned int)std::strtoul(l_digits.c_str(), nullptr, 16));
	return true;
}

bool ColorPicker::draw(const char* p_ID, const ImVec2& p_min, const ImVec2& p_max, float* p_color)
{
	const ImVec2 l_padding(14.0f, 14.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, l_padding);
	const bool l_isOpen = theme::beginCard(p_ID, p_min, p_max, WIDTH + 2.0f * l_padding.x);
	if (!l_isOpen)
	{
		ImGui::PopStyleVar();
		return false;
	}
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 12.0f));

	bool l_hasChanged = drawPalette(p_color);
	updateShade(p_color);
	const ImVec2 l_shadesCorner = ImGui::GetCursorScreenPos();
	bool l_isShadeNew = drawShades();
	const ImVec2 l_huesCorner = ImGui::GetCursorScreenPos();
	l_isShadeNew |= drawHues();
	if (l_isShadeNew)
	{
		useShade(p_color);
		l_hasChanged = true;
	}
	l_hasChanged |= drawCode(p_color);
	updateShade(p_color);

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	drawHandle(l_drawList, l_shadesCorner + ImVec2(WIDTH * s_shade.m_saturation, SHADES_HEIGHT * (1.0f - s_shade.m_brightness)), toColor(p_color));
	drawHandle(l_drawList, l_huesCorner + ImVec2(HANDLE_RADIUS + (WIDTH - 2.0f * HANDLE_RADIUS) * s_shade.m_hue, HUES_HEIGHT * 0.5f), fromHue(s_shade.m_hue));

	// The first Escape only stops the typing.
	if ((ImGui::IsKeyPressed(ImGuiKey_Escape) && GImGui->ActiveIdPreviousFrame == 0) || ImGui::IsKeyPressed(ImGuiKey_Enter))
	{
		ImGui::CloseCurrentPopup();
	}
	ImGui::PopStyleVar();
	theme::endCard();
	ImGui::PopStyleVar();
	return l_hasChanged;
}

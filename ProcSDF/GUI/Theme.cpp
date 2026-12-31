#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/Theme.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <map>
#include <unordered_map>
#include "ImGUI/imgui_internal.h"
#include "GUI/Fonts.h"
#include "GUI/ItemFinder.h"

// COLORS AND ICONS

ImU32 theme::mix(ImU32 p_from, ImU32 p_to, float p_part)
{
	return ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(p_from), ImGui::ColorConvertU32ToFloat4(p_to), ImSaturate(p_part)));
}

ImU32 theme::fade(ImU32 p_color, float p_opacity)
{
	ImVec4 l_color = ImGui::ColorConvertU32ToFloat4(p_color);
	l_color.w *= ImSaturate(p_opacity);
	return ImGui::ColorConvertFloat4ToU32(l_color);
}

ImU32 theme::getColor(const NodeType& p_type)
{
	if (p_type.m_isCustom)
	{
		return rgb(0x3FD0C9);
	}
	switch (p_type.m_kind)
	{
	case NodeKind::SHAPE: return rgb(0xFF6F91);
	case NodeKind::OPERATION: return BLUE;
	case NodeKind::OBJECT: return rgb(0x5FD38D);
	default: return p_type.m_group == "Move" ? rgb(0xFFB454) : PURPLE;
	}
}

const char* theme::getIcon(const NodeType& p_type)
{
	static const std::map<std::string, const char*> s_icons = {
		{ "Sphere", ICON_SPHERE }, { "Box", ICON_CUBE }, { "RoundBox", ICON_SQUARE }, { "BoxFrame", ICON_BOUNDING_BOX },
		{ "Cylinder", ICON_CYLINDER }, { "Capsule", ICON_PILL }, { "Cone", ICON_TRAFFIC_CONE }, { "Torus", ICON_LIFEBUOY },
		{ "Text", ICON_TEXT_T },
		{ "Union", ICON_UNITE }, { "Subtraction", ICON_SUBTRACT }, { "Intersection", ICON_INTERSECT },
		{ "Round", ICON_ARROWS_OUT }, { "Onion", ICON_RECORD },
		{ "Translation", ICON_ARROWS_OUT_CARDINAL }, { "Rotation_X", ICON_ARROW_CLOCKWISE }, { "Rotation_Y", ICON_ARROW_CLOCKWISE },
		{ "Rotation_Z", ICON_ARROW_CLOCKWISE }, { "Scale", ICON_RESIZE },
		{ "Twist", ICON_SPIRAL }, { "Bend", ICON_RAINBOW }, { "Repeat", ICON_DOTS_NINE }, { "Mirror", ICON_FLIP_HORIZONTAL },
		{ "Object node", ICON_PAINT_BRUSH },
		{ "New shape", ICON_CODE }, { "New operation", ICON_CODE }, { "New transform", ICON_CODE },
	};
	const auto l_icon = s_icons.find(p_type.m_name);
	return p_type.m_isCustom || l_icon == s_icons.end() ? ICON_PUZZLE_PIECE : l_icon->second;
}

const char* theme::getIcon(const SettingGroup& p_group)
{
	static const std::map<std::string, const char*> s_icons = {
		{ "sky", ICON_CLOUD_SUN }, { "sun", ICON_SUN }, { "light", ICON_SUN }, { "lamp", ICON_LIGHTBULB }, { "camera", ICON_CAMERA },
		{ "lens", ICON_APERTURE }, { "focus", ICON_APERTURE }, { "ground", ICON_MOUNTAINS }, { "floor", ICON_MOUNTAINS },
		{ "fog", ICON_WIND }, { "look", ICON_PALETTE }, { "style", ICON_PALETTE }, { "colors", ICON_PALETTE }, { "picture", ICON_IMAGE },
		{ "quality", ICON_GEAR_SIX }, { "debug", ICON_BUG },
	};
	const auto l_icon = s_icons.find(p_group.m_key);
	return l_icon == s_icons.end() ? ICON_SLIDERS_HORIZONTAL : l_icon->second;
}

const char* theme::getIcon(MaterialKind p_kind)
{
	switch (p_kind)
	{
	case MaterialKind::METAL: return ICON_SPARKLE;
	case MaterialKind::GLASS: return ICON_DROP;
	case MaterialKind::LIGHT:
	case MaterialKind::GLOW: return ICON_LIGHTBULB;
	case MaterialKind::PATTERN:
	case MaterialKind::CUSTOM: return ICON_PUZZLE_PIECE;
	default: return ICON_PALETTE;
	}
}

void theme::applyStyle()
{
	ImGuiStyle& l_style = ImGui::GetStyle();
	const auto l_set = [&l_style](ImGuiCol p_index, ImU32 p_color) {
		l_style.Colors[p_index] = ImGui::ColorConvertU32ToFloat4(p_color);
	};
	const ImU32 l_nothing = IM_COL32(0, 0, 0, 0);
	l_set(ImGuiCol_Text, TEXT);
	l_set(ImGuiCol_TextDisabled, fade(QUIET, 0.7f));
	l_set(ImGuiCol_WindowBg, BACKGROUND);
	l_set(ImGuiCol_ChildBg, l_nothing);
	l_set(ImGuiCol_PopupBg, PANEL);
	l_set(ImGuiCol_Border, fade(TEXT, 0.08f));
	l_set(ImGuiCol_BorderShadow, l_nothing);
	l_set(ImGuiCol_FrameBg, FIELD);
	l_set(ImGuiCol_FrameBgHovered, HOVER);
	l_set(ImGuiCol_FrameBgActive, HOVER);
	l_set(ImGuiCol_ScrollbarBg, l_nothing);
	l_set(ImGuiCol_ScrollbarGrab, HOVER);
	l_set(ImGuiCol_ScrollbarGrabHovered, fade(QUIET, 0.6f));
	l_set(ImGuiCol_ScrollbarGrabActive, QUIET);
	l_set(ImGuiCol_CheckMark, PINK);
	l_set(ImGuiCol_SliderGrab, PINK);
	l_set(ImGuiCol_SliderGrabActive, PINK);
	l_set(ImGuiCol_Button, FIELD);
	l_set(ImGuiCol_ButtonHovered, HOVER);
	l_set(ImGuiCol_ButtonActive, HOVER);
	l_set(ImGuiCol_Header, FIELD);
	l_set(ImGuiCol_HeaderHovered, HOVER);
	l_set(ImGuiCol_HeaderActive, HOVER);
	l_set(ImGuiCol_Separator, fade(TEXT, 0.08f));
	l_set(ImGuiCol_SeparatorHovered, PINK);
	l_set(ImGuiCol_SeparatorActive, PINK);
	l_set(ImGuiCol_ResizeGrip, l_nothing);
	l_set(ImGuiCol_TextSelectedBg, fade(PINK, 0.45f));
	l_set(ImGuiCol_NavHighlight, PINK);
	l_set(ImGuiCol_ModalWindowDimBg, fade(rgb(0x0D0A1A), 0.6f));

	l_style.WindowPadding = ImVec2(14.0f, 14.0f);
	l_style.FramePadding = ImVec2(10.0f, (ROW_SIZE - TEXT_SIZE) * 0.5f);
	l_style.ItemSpacing = ImVec2(8.0f, 8.0f);
	l_style.ItemInnerSpacing = ImVec2(6.0f, 6.0f);
	l_style.IndentSpacing = 14.0f;
	l_style.ScrollbarSize = 10.0f;
	l_style.GrabMinSize = 14.0f;
	l_style.WindowRounding = CARD_ROUNDING;
	l_style.ChildRounding = CARD_ROUNDING;
	l_style.PopupRounding = CARD_ROUNDING;
	l_style.FrameRounding = FIELD_ROUNDING;
	l_style.ScrollbarRounding = 5.0f;
	l_style.GrabRounding = 7.0f;
	l_style.WindowBorderSize = 0.0f;
	l_style.ChildBorderSize = 0.0f;
	l_style.PopupBorderSize = 0.0f;
	l_style.FrameBorderSize = 0.0f;
	// Rounder curves than usual.
	l_style.CircleTessellationMaxError = 0.15f;
}

// FONTS

static const float LARGE_TEXT_SIZE = 40.0f;
// Icons are a bit bigger than letters and have their middle at the middle of the capital letters.
static const float ICON_SCALE = 0.98f;
static const float ICON_OFFSET = 0.4375f * ICON_SCALE - 0.2584f;

static ImFont* s_regular = nullptr;
static ImFont* s_bold = nullptr;
static ImFont* s_small = nullptr;
static ImFont* s_title = nullptr;
static ImFont* s_code = nullptr;
static ImFont* s_largeRegular = nullptr;
static ImFont* s_largeBold = nullptr;

static ImFont* addFont(const unsigned char* p_data, int p_dataSize, float p_size, const ImWchar* p_characters)
{
	ImFontAtlas* l_atlas = ImGui::GetIO().Fonts;
	ImFontConfig l_config;
	l_config.FontDataOwnedByAtlas = false;
	// Big letters look the same without the extra precision, and they would take a lot of memory with it.
	l_config.OversampleH = p_size > 30.0f ? 1 : 2;
	ImFont* l_font = l_atlas->AddFontFromMemoryTTF((void*)p_data, p_dataSize, p_size, &l_config, p_characters);

	static const ImWchar s_icons[] = { 0xE000, 0xE1FF, 0 };
	static const ImWchar s_boldIcons[] = { 0xE200, 0xE2FF, 0 };
	l_config.MergeMode = true;
	l_config.OversampleH = 1;
	l_config.GlyphOffset.y = std::round(ICON_OFFSET * p_size);
	l_atlas->AddFontFromMemoryTTF((void*)fonts::ICONS, fonts::ICONS_SIZE, std::round(ICON_SCALE * p_size), &l_config, s_icons);
	l_atlas->AddFontFromMemoryTTF((void*)fonts::BOLD_ICONS, fonts::BOLD_ICONS_SIZE, std::round(ICON_SCALE * p_size), &l_config, s_boldIcons);
	return l_font;
}

// Hindi and Japanese only go into one font, because hundreds of signs in every size would take a lot of memory.
static void addOtherScripts(float p_size)
{
	static const ImWchar s_hindi[] = { 0x900, 0x97F, 0 };
	static const ImWchar s_japanese[] = { 0x3000, 0x30FF, 0x4E00, 0x9FFF, 0xFF01, 0xFF5E, 0 };
	ImFontConfig l_config;
	l_config.FontDataOwnedByAtlas = false;
	l_config.MergeMode = true;
	l_config.OversampleH = 1;
	ImFontAtlas* l_atlas = ImGui::GetIO().Fonts;
	// About as big as the Latin letters look, and not higher than a line.
	l_atlas->AddFontFromMemoryTTF((void*)fonts::BALOO_BOLD, fonts::BALOO_BOLD_SIZE, std::round(0.9f * p_size), &l_config, s_hindi);
	l_atlas->AddFontFromMemoryTTF((void*)fonts::MPLUS_BOLD, fonts::MPLUS_BOLD_SIZE, std::round(0.86f * p_size), &l_config, s_japanese);
}

void theme::loadFonts(float p_pixelScale)
{
	static const ImWchar s_all[] = { 0x20, 0x17F, 0x2010, 0x2212, 0 };
	static const ImWchar s_common[] = { 0x20, 0xFF, 0x2010, 0x2212, 0 };
	ImGui::GetIO().Fonts->Clear();
	ImGui::GetIO().FontGlobalScale = 1.0f / p_pixelScale;
	s_regular = addFont(fonts::NUNITO_REGULAR, fonts::NUNITO_REGULAR_SIZE, TEXT_SIZE * p_pixelScale, s_all);
	addOtherScripts(TEXT_SIZE * p_pixelScale);
	s_bold = addFont(fonts::NUNITO_BOLD, fonts::NUNITO_BOLD_SIZE, TEXT_SIZE * p_pixelScale, s_all);
	s_small = addFont(fonts::NUNITO_REGULAR, fonts::NUNITO_REGULAR_SIZE, 16.0f * p_pixelScale, s_all);
	s_title = addFont(fonts::NUNITO_BOLD, fonts::NUNITO_BOLD_SIZE, 27.0f * p_pixelScale, s_common);
	s_code = addFont(fonts::JETBRAINS_MONO, fonts::JETBRAINS_MONO_SIZE, 18.0f * p_pixelScale, s_common);
	s_largeRegular = addFont(fonts::NUNITO_REGULAR, fonts::NUNITO_REGULAR_SIZE, LARGE_TEXT_SIZE * p_pixelScale, s_common);
	s_largeBold = addFont(fonts::NUNITO_BOLD, fonts::NUNITO_BOLD_SIZE, LARGE_TEXT_SIZE * p_pixelScale, s_common);
}

void theme::pushFont(Font p_font)
{
	ImGui::PushFont(p_font == Font::BOLD ? s_bold : p_font == Font::SMALL ? s_small : p_font == Font::TITLE ? s_title : p_font == Font::CODE ? s_code : s_regular);
}

void theme::popFont()
{
	ImGui::PopFont();
}

static ImFont* getFontFor(const std::string& p_text, float p_size, bool p_isBold)
{
	// In UTF-8 everything from 0x900 on starts with one of these.
	if (std::any_of(p_text.begin(), p_text.end(), [](char p_byte) { const unsigned char l_byte = p_byte; return l_byte == 0xE0 || (l_byte >= 0xE3 && l_byte != 0xEE); }))
	{
		return s_regular;
	}
	if (p_size > theme::TEXT_SIZE * 1.15f)
	{
		return p_isBold ? s_largeBold : s_largeRegular;
	}
	return p_isBold ? s_bold : p_size < 17.0f ? s_small : s_regular;
}

ImVec2 theme::getTextSize(const std::string& p_text, float p_size, bool p_isBold)
{
	return getFontFor(p_text, p_size, p_isBold)->CalcTextSizeA(p_size, FLT_MAX, 0.0f, p_text.c_str());
}

void theme::drawText(ImDrawList* p_drawList, const ImVec2& p_position, ImU32 p_color, const std::string& p_text, float p_size, bool p_isBold)
{
	p_drawList->AddText(getFontFor(p_text, p_size, p_isBold), p_size, p_position, ImGui::GetColorU32(p_color), p_text.c_str());
}

void theme::drawTextCentered(ImDrawList* p_drawList, const ImVec2& p_middle, ImU32 p_color, const std::string& p_text, float p_size, bool p_isBold)
{
	drawText(p_drawList, p_middle - getTextSize(p_text, p_size, p_isBold) * 0.5f, p_color, p_text, p_size, p_isBold);
}

std::string theme::shorten(const std::string& p_text, float p_width, float p_size, bool p_isBold)
{
	const ImFont* l_font = getFontFor(p_text, p_size, p_isBold);
	const char* l_end = nullptr;
	const char* l_textEnd = p_text.c_str() + p_text.size();
	if (l_font->CalcTextSizeA(p_size, FLT_MAX, 0.0f, p_text.c_str(), l_textEnd).x <= p_width)
	{
		return p_text;
	}
	const std::string l_dots = "\xe2\x80\xa6";
	l_font->CalcTextSizeA(p_size, std::max(p_width - getTextSize(l_dots, p_size, p_isBold).x, 1.0f), 0.0f, p_text.c_str(), l_textEnd, &l_end);
	std::string l_text(p_text.c_str(), l_end);
	while (!l_text.empty() && (l_text.back() == ' ' || l_text.back() == ',' || l_text.back() == '.'))
	{
		l_text.pop_back();
	}
	return l_text + l_dots;
}

// ANIMATIONS

struct Animation
{
	float m_value = 0.0f;
	float m_velocity = 0.0f;
	int m_lastFrame = -1;
};
static std::unordered_map<ImGuiID, Animation> s_animations;
static bool s_isAnimating = false;
static bool s_isAnimated = true;

void theme::startFrame()
{
	s_isAnimating = false;
	const int l_frame = ImGui::GetFrameCount();
	if (l_frame % 1000 == 0)
	{
		for (auto l_entry = s_animations.begin(); l_entry != s_animations.end();)
		{
			l_entry = l_entry->second.m_lastFrame < l_frame - 1000 ? s_animations.erase(l_entry) : std::next(l_entry);
		}
	}
}

static Animation& getAnimation(ImGuiID p_ID, float p_start)
{
	Animation& l_animation = s_animations[p_ID];
	const int l_frame = ImGui::GetFrameCount();
	if (l_animation.m_lastFrame < l_frame - 1)
	{
		l_animation.m_value = p_start;
		l_animation.m_velocity = 0.0f;
	}
	l_animation.m_lastFrame = l_frame;
	return l_animation;
}

float theme::animate(ImGuiID p_ID, float p_target, float p_start, float p_speed)
{
	Animation& l_animation = getAnimation(p_ID, p_start);
	approach(l_animation.m_value, p_target, p_speed);
	return l_animation.m_value;
}

float theme::spring(ImGuiID p_ID, float p_target, float p_start)
{
	Animation& l_animation = getAnimation(p_ID, p_start);
	spring(l_animation.m_value, l_animation.m_velocity, p_target);
	return l_animation.m_value;
}

void theme::approach(float& p_value, float p_target, float p_speed, float p_precision)
{
	p_value += (p_target - p_value) * (1.0f - std::exp(-p_speed * std::min(ImGui::GetIO().DeltaTime, 0.05f)));
	if (std::fabs(p_target - p_value) < p_precision || !s_isAnimated)
	{
		p_value = p_target;
	}
	s_isAnimating |= p_value != p_target;
}

void theme::spring(float& p_value, float& p_velocity, float p_target)
{
	const float l_step = 1.0f / 240.0f;
	for (float l_time = std::min(ImGui::GetIO().DeltaTime, 0.05f); l_time > 0.0f; l_time -= l_step)
	{
		p_velocity += (380.0f * (p_target - p_value) - 24.0f * p_velocity) * l_step;
		p_value += p_velocity * l_step;
	}
	if ((std::fabs(p_target - p_value) < 0.003f && std::fabs(p_velocity) < 0.03f) || !s_isAnimated)
	{
		p_value = p_target;
		p_velocity = 0.0f;
	}
	s_isAnimating |= p_value != p_target;
}

void theme::requestFrame()
{
	s_isAnimating = true;
}

bool theme::isAnimating()
{
	return s_isAnimating;
}

void theme::setAnimated(bool p_isAnimated)
{
	s_isAnimated = p_isAnimated;
}

bool theme::isAnimated()
{
	return s_isAnimated;
}

// WIDGETS

// How far down the front of a button goes when it is pressed.
static const float BUTTON_DEPTH = 3.0f;

bool theme::button(const std::string& p_label, Look p_look, float p_width)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return false;
	}
	const ImGuiID l_ID = l_window->GetID(p_label.c_str());
	const std::string l_text = p_label.substr(0, p_label.find("##"));
	const ImVec2 l_textSize = getTextSize(l_text, TEXT_SIZE, true);
	const ImVec2 l_size = ImGui::CalcItemSize(ImVec2(p_width, 0.0f), l_textSize.x + 30.0f, ROW_SIZE + BUTTON_DEPTH);
	const ImRect l_rect(l_window->DC.CursorPos, l_window->DC.CursorPos + l_size);
	ImGui::ItemSize(l_size);
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld);
	const float l_hover = animate(l_ID, l_isHovered ? 1.0f : 0.0f, 0.0f);
	const float l_press = animate(ImHashStr("press", 0, l_ID), l_isHeld && l_isHovered ? 1.0f : 0.0f, 0.0f, 40.0f);

	const bool l_isQuiet = p_look == Look::QUIET;
	const ImU32 l_color = p_look == Look::PRIMARY ? PINK : p_look == Look::DANGER ? RED : FIELD;
	const ImU32 l_front = l_isQuiet ? fade(FIELD, l_hover) : p_look == Look::NORMAL ? mix(FIELD, HOVER, l_hover) : mix(l_color, TEXT, 0.15f * l_hover);
	const ImVec2 l_down(0.0f, BUTTON_DEPTH * (l_isQuiet ? 0.5f : l_press));
	const ImVec2 l_max(l_rect.Max.x, l_rect.Max.y - BUTTON_DEPTH);
	ImDrawList* l_drawList = l_window->DrawList;
	if (!l_isQuiet)
	{
		l_drawList->AddRectFilled(ImVec2(l_rect.Min.x, l_rect.Min.y + BUTTON_DEPTH), l_rect.Max, ImGui::GetColorU32(mix(l_color, rgb(0x0D0A1A), 0.4f)), FIELD_ROUNDING + 2.0f);
	}
	l_drawList->AddRectFilled(l_rect.Min + l_down, l_max + l_down, ImGui::GetColorU32(l_front), FIELD_ROUNDING + 2.0f);
	const ImU32 l_textColor = p_look == Look::PRIMARY || p_look == Look::DANGER ? INK : l_isQuiet ? mix(QUIET, TEXT, l_hover) : TEXT;
	drawTextCentered(l_drawList, (l_rect.Min + l_max) * 0.5f + l_down, l_textColor, l_text, TEXT_SIZE, true);
	ItemFinder::add(p_label, l_rect.Min, l_rect.Max);
	return l_isPressed;
}

bool theme::iconButton(const char* p_icon, const std::string& p_name, bool p_isOn, const std::string& p_shortcut, float p_size)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return false;
	}
	const ImGuiID l_ID = l_window->GetID(p_name.c_str());
	const ImRect l_rect(l_window->DC.CursorPos, l_window->DC.CursorPos + ImVec2(p_size, p_size));
	ImGui::ItemSize(l_rect.GetSize());
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld);
	const float l_hover = animate(l_ID, l_isHovered ? 1.0f : 0.0f, 0.0f);
	const float l_scale = spring(ImHashStr("scale", 0, l_ID), l_isHeld ? 0.86f : l_isHovered ? 1.08f : 1.0f, 1.0f);

	const ImU32 l_background = p_isOn ? PINK : fade(HOVER, l_hover);
	l_window->DrawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(l_background), FIELD_ROUNDING);
	drawTextCentered(l_window->DrawList, l_rect.GetCenter(), p_isOn ? INK : mix(QUIET, TEXT, l_hover), p_icon, p_size * 0.6f * l_scale);
	ItemFinder::add(p_name, l_rect.Min, l_rect.Max);
	const std::string l_name = p_name.substr(0, p_name.find("##"));
	tooltip(p_shortcut.empty() ? l_name : l_name + "  (" + p_shortcut + ")");
	return l_isPressed;
}

bool theme::chip(const char* p_icon, const std::string& p_label, bool p_isOn, float p_width)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return false;
	}
	const ImGuiID l_ID = l_window->GetID(p_label.c_str());
	const std::string l_text = p_label.substr(0, p_label.find("##"));
	const float l_iconWidth = 24.0f, l_textWidth = getTextSize(l_text).x;
	const ImVec2 l_size = ImGui::CalcItemSize(ImVec2(p_width, 0.0f), l_iconWidth + l_textWidth + 20.0f, ROW_SIZE);
	const ImRect l_rect(l_window->DC.CursorPos, l_window->DC.CursorPos + l_size);
	ImGui::ItemSize(l_size);
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld);
	const float l_hover = animate(l_ID, l_isHovered ? 1.0f : 0.0f, 0.0f);
	const float l_state = animate(ImHashStr("on", 0, l_ID), p_isOn ? 1.0f : 0.0f, p_isOn ? 1.0f : 0.0f);
	const ImU32 l_textColor = mix(mix(QUIET, TEXT, l_hover), INK, l_state);
	l_window->DrawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(mix(mix(FIELD, HOVER, l_hover), PINK, l_state)), ROW_SIZE * 0.5f);
	const float l_left = l_rect.GetCenter().x - (l_iconWidth + l_textWidth) * 0.5f;
	drawTextCentered(l_window->DrawList, ImVec2(l_left + 9.0f, l_rect.GetCenter().y), l_textColor, p_icon);
	drawText(l_window->DrawList, ImVec2(l_left + l_iconWidth, l_rect.GetCenter().y - TEXT_SIZE * 0.5f), l_textColor, l_text);
	ItemFinder::add(p_label, l_rect.Min, l_rect.Max);
	return l_isPressed;
}

bool theme::toggle(const std::string& p_ID, bool& p_isOn)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return false;
	}
	const ImGuiID l_ID = l_window->GetID(p_ID.c_str());
	const ImRect l_rect(l_window->DC.CursorPos, l_window->DC.CursorPos + ImVec2(46.0f, ROW_SIZE));
	ImGui::ItemSize(l_rect.GetSize());
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld);
	if (l_isPressed)
	{
		p_isOn = !p_isOn;
		ImGui::MarkItemEdited(l_ID);
	}
	const float l_state = spring(l_ID, p_isOn ? 1.0f : 0.0f, p_isOn ? 1.0f : 0.0f);
	const float l_radius = 12.0f;
	const ImVec2 l_middle = l_rect.GetCenter();
	ImDrawList* l_drawList = l_window->DrawList;
	l_drawList->AddRectFilled(ImVec2(l_rect.Min.x, l_middle.y - l_radius), ImVec2(l_rect.Max.x, l_middle.y + l_radius),
		ImGui::GetColorU32(mix(l_isHovered ? HOVER : FIELD, PINK, l_state)), l_radius);
	l_drawList->AddCircleFilled(ImVec2(ImLerp(l_rect.Min.x + l_radius, l_rect.Max.x - l_radius, l_state), l_middle.y), l_radius - 3.5f, ImGui::GetColorU32(TEXT));
	ItemFinder::add(p_ID, l_rect.Min, l_rect.Max);
	return l_isPressed;
}

void theme::tooltip(const std::string& p_text)
{
	if (p_text.empty() || !ImGui::IsItemHovered())
	{
		return;
	}
	if (GImGui->HoveredIdTimer < 0.45f && GImGui->HoveredId != 0)
	{
		// Frames only come when something needs them.
		requestFrame();
		return;
	}
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 8.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, FIELD_ROUNDING);
	ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, FIELD_ROUNDING);
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
	ImGui::PushStyleColor(ImGuiCol_PopupBg, rgb(0x100D1F));
	ImGui::BeginTooltip();
	pushFont(Font::REGULAR);
	ImGui::PushTextWrapPos(280.0f);
	ImGui::TextUnformatted(p_text.c_str());
	ImGui::PopTextWrapPos();
	popFont();
	ImGui::EndTooltip();
	ImGui::PopStyleColor();
	ImGui::PopStyleVar(4);
}

int theme::options(const std::string& p_label, const std::vector<std::string>& p_options, int p_chosen)
{
	const ImRect l_rect(ImGui::GetCursorScreenPos(), ImGui::GetCursorScreenPos() + ImVec2(ImGui::GetContentRegionAvail().x, ROW_SIZE));
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(FIELD), FIELD_ROUNDING);
	drawText(l_drawList, ImVec2(l_rect.Min.x + 10.0f, l_rect.GetCenter().y - TEXT_SIZE * 0.5f), QUIET, p_label);

	ImGui::PushID(p_label.c_str());
	std::vector<ImRect> l_places(p_options.size());
	float l_end = l_rect.Max.x - 4.0f;
	for (int i = (int)p_options.size() - 1; i >= 0; i--)
	{
		const float l_width = getTextSize(p_options[i], TEXT_SIZE, true).x + 20.0f;
		l_places[i] = ImRect(l_end - l_width, l_rect.Min.y + 4.0f, l_end, l_rect.Max.y - 4.0f);
		l_end -= l_width + 2.0f;
	}
	// What marks the chosen one slides to it.
	const ImRect& l_target = l_places[p_chosen];
	const float l_left = spring(ImGui::GetID("left"), l_target.Min.x, l_target.Min.x), l_right = spring(ImGui::GetID("right"), l_target.Max.x, l_target.Max.x);
	l_drawList->AddRectFilled(ImVec2(l_left, l_target.Min.y), ImVec2(l_right, l_target.Max.y), ImGui::GetColorU32(PINK), 8.0f);
	int l_chosen = p_chosen;
	for (int i = 0; i < (int)p_options.size(); i++)
	{
		ImGui::SetCursorScreenPos(l_places[i].Min);
		if (ImGui::InvisibleButton(p_options[i].c_str(), l_places[i].GetSize()))
		{
			l_chosen = i;
		}
		const float l_hover = animate(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
		const float l_choice = animate(ImHashStr("chosen", 0, ImGui::GetItemID()), i == p_chosen ? 1.0f : 0.0f, i == p_chosen ? 1.0f : 0.0f);
		drawTextCentered(l_drawList, l_places[i].GetCenter(), mix(mix(QUIET, TEXT, l_hover), INK, l_choice), p_options[i], TEXT_SIZE, true);
		ItemFinder::add(p_options[i], l_places[i].Min, l_places[i].Max);
	}
	ImGui::PopID();
	ImGui::SetCursorScreenPos(l_rect.Min);
	ImGui::Dummy(l_rect.GetSize());
	return l_chosen;
}

void theme::heading(const std::string& p_text)
{
	pushFont(Font::BOLD);
	ImGui::PushStyleColor(ImGuiCol_Text, QUIET);
	ImGui::TextUnformatted(p_text.c_str());
	ImGui::PopStyleColor();
	popFont();
}

// MENUS AND DIALOGS

// Menus and dialogs fade in. The alpha is only pushed while they are open.
static void pushAppearance()
{
	const float l_opacity = theme::animate(ImGui::GetID("##appearance"), 1.0f, 0.0f, 22.0f);
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	ImDrawList* l_drawList = l_window->DrawList;
	l_drawList->PushClipRectFullScreen();
	theme::drawShadow(l_drawList, l_window->Pos, l_window->Pos + l_window->Size, theme::CARD_ROUNDING, 44.0f, 0.3f * l_opacity);
	l_drawList->PopClipRect();
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * l_opacity);
}

bool theme::beginMenu(const char* p_ID, float p_width)
{
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 8.0f));
	if (p_width > 0.0f)
	{
		ImGui::SetNextWindowSize(ImVec2(p_width, 0.0f));
	}
	const bool l_isOpen = ImGui::BeginPopup(p_ID, ImGuiWindowFlags_NoMove);
	ImGui::PopStyleVar();
	if (l_isOpen)
	{
		pushAppearance();
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 2.0f));
		if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape))
		{
			ImGui::CloseCurrentPopup();
		}
	}
	return l_isOpen;
}

void theme::endMenu()
{
	ImGui::PopStyleVar(2);
	ImGui::EndPopup();
}

bool theme::menuItem(const char* p_icon, const std::string& p_label, const std::string& p_shortcut, ImU32 p_iconColor)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return false;
	}
	const ImGuiID l_ID = l_window->GetID(p_label.c_str());
	const std::string l_text = p_label.substr(0, p_label.find("##"));
	const float l_iconWidth = 34.0f, l_shortcutWidth = p_shortcut.empty() ? 0.0f : getTextSize(p_shortcut, 16.0f).x + 24.0f;
	const float l_neededWidth = l_iconWidth + getTextSize(l_text).x + l_shortcutWidth + 14.0f;
	const ImVec2 l_size(std::max(l_neededWidth, ImGui::GetContentRegionAvail().x), ROW_SIZE);
	const ImRect l_rect(l_window->DC.CursorPos, l_window->DC.CursorPos + l_size);
	// Only what is needed counts for the width of the menu, or it could never get narrower.
	ImGui::ItemSize(ImVec2(l_neededWidth, l_size.y));
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		return false;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld, ImGuiButtonFlags_NoHoldingActiveId);
	const float l_hover = animate(l_ID, l_isHovered ? 1.0f : 0.0f, 0.0f, 30.0f);
	ImDrawList* l_drawList = l_window->DrawList;
	const float l_middle = l_rect.GetCenter().y;
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(fade(HOVER, l_hover)), FIELD_ROUNDING);
	drawTextCentered(l_drawList, ImVec2(l_rect.Min.x + 18.0f, l_middle), p_iconColor, p_icon);
	drawText(l_drawList, ImVec2(l_rect.Min.x + l_iconWidth, l_middle - TEXT_SIZE * 0.5f), TEXT, l_text);
	if (!p_shortcut.empty())
	{
		drawText(l_drawList, ImVec2(l_rect.Max.x - l_shortcutWidth + 14.0f, l_middle - 8.0f), QUIET, p_shortcut, 16.0f);
	}
	ItemFinder::add(p_label, l_rect.Min, l_rect.Max);
	if (l_isPressed)
	{
		ImGui::CloseCurrentPopup();
	}
	return l_isPressed;
}

bool theme::beginDialog(const std::string& p_title, float p_width, bool p_canClose)
{
	const ImVec2 l_screen = ImGui::GetIO().DisplaySize;
	ImGui::SetNextWindowPos(l_screen * 0.5f, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(std::min(p_width, l_screen.x - 32.0f), 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24.0f, 20.0f));
	const bool l_isOpen = ImGui::BeginPopupModal(p_title.c_str(), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
	ImGui::PopStyleVar();
	if (!l_isOpen)
	{
		return false;
	}
	pushAppearance();
	pushFont(Font::TITLE);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(p_title.substr(0, p_title.find("##")).c_str());
	popFont();
	if (!p_canClose)
	{
		return true;
	}
	ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - ROW_SIZE);
	const bool l_isClickedOutside = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) && !ImGui::IsWindowAppearing();
	if (iconButton(ICON_X, "Close") || l_isClickedOutside || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::GetIO().WantTextInput))
	{
		ImGui::CloseCurrentPopup();
	}
	return true;
}

void theme::endDialog()
{
	ImGui::PopStyleVar();
	ImGui::EndPopup();
}

bool theme::beginCard(const char* p_ID, const ImVec2& p_min, const ImVec2& p_max, float p_width, bool p_isPopup)
{
	if (p_isPopup && !ImGui::IsPopupOpen(p_ID))
	{
		return false;
	}
	// Where a card goes depends on how high it was in the last frame.
	static std::unordered_map<ImGuiID, float> s_heights;
	float& l_height = s_heights[ImGui::GetID(p_ID)];

	// Rows can be scrolled partly or completely out of their panel.
	const ImRect& l_panel = ImGui::GetCurrentWindow()->ClipRect;
	const float l_top = std::max(p_min.y, l_panel.Min.y), l_bottom = std::min(p_max.y, l_panel.Max.y);
	const bool l_isVisible = l_top < l_bottom;
	const float l_gap = 24.0f, l_margin = 8.0f, l_middle = std::max(std::min((l_top + l_bottom) * 0.5f, l_panel.Max.y), l_panel.Min.y);
	const ImVec2 l_screen = ImGui::GetIO().DisplaySize;
	const ImVec2 l_end = l_screen - ImVec2(p_width + l_margin, l_height + l_margin);
	const bool l_isRight = p_max.x + l_gap <= l_end.x;
	const bool l_isBeside = l_isRight || p_min.x - l_gap - p_width >= l_margin;
	ImVec2 l_position(l_isRight ? p_max.x + l_gap : p_min.x - l_gap - p_width, l_middle - 48.0f);
	if (!l_isBeside)
	{
		l_position = ImVec2(p_min.x, p_max.y + l_margin <= l_end.y ? p_max.y + l_margin : p_min.y - l_margin - l_height);
	}
	l_position = ImVec2(std::round(std::max(std::min(l_position.x, l_end.x), l_margin)), std::round(std::max(std::min(l_position.y, l_end.y), l_margin)));
	ImGui::SetNextWindowPos(l_position);
	ImGui::SetNextWindowSize(ImVec2(p_width, 0.0f));

	const ImGuiWindowFlags l_flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
		| ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
	ImGui::PushStyleColor(ImGuiCol_WindowBg, PANEL);
	// The window behind everything has no round corners, and this would take that over.
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, CARD_ROUNDING);
	const bool l_isOpen = p_isPopup ? ImGui::BeginPopup(p_ID, l_flags) : ImGui::Begin(p_ID, nullptr, l_flags);
	ImGui::PopStyleVar();
	ImGui::PopStyleColor();
	if (!l_isOpen)
	{
		if (!p_isPopup)
		{
			ImGui::End();
		}
		return false;
	}
	l_height = ImGui::GetWindowHeight();
	pushAppearance();
	if (l_isBeside && l_isVisible && l_middle > l_position.y + CARD_ROUNDING + 9.0f && l_middle < l_position.y + l_height - CARD_ROUNDING - 9.0f)
	{
		const float l_side = l_isRight ? l_position.x + 1.0f : l_position.x + p_width - 1.0f;
		ImDrawList* l_drawList = ImGui::GetWindowDrawList();
		l_drawList->PushClipRectFullScreen();
		l_drawList->AddTriangleFilled(ImVec2(l_side, l_middle - 9.0f), ImVec2(l_side, l_middle + 9.0f), ImVec2(l_side + (l_isRight ? -10.0f : 10.0f), l_middle), ImGui::GetColorU32(PANEL));
		l_drawList->PopClipRect();
	}
	return true;
}

void theme::endCard()
{
	ImGui::PopStyleVar();
	if (ImGui::GetCurrentWindow()->Flags & ImGuiWindowFlags_Popup)
	{
		ImGui::EndPopup();
	}
	else
	{
		ImGui::End();
	}
}

// DRAWING

void theme::drawShadow(ImDrawList* p_drawList, const ImVec2& p_min, const ImVec2& p_max, float p_rounding, float p_size, float p_opacity)
{
	// Rings of triangles, with colors that fade into each other. Lines next to each other would leave stripes.
	const int l_rings = 10, l_cornerPoints = 9, l_points = 4 * l_cornerPoints;
	const ImVec2 l_uv = ImGui::GetFontTexUvWhitePixel();
	p_drawList->PrimReserve(l_rings * l_points * 6, (l_rings + 1) * l_points);
	const unsigned int l_first = p_drawList->_VtxCurrentIdx;
	for (int i = 0; i <= l_rings; i++)
	{
		const float l_strength = 1.0f - (float)i / l_rings, l_distance = p_size * i / l_rings;
		const ImU32 l_color = fade(IM_COL32(8, 5, 20, 255), p_opacity * l_strength * l_strength);
		for (int j = 0; j < l_points; j++)
		{
			const int l_corner = j / l_cornerPoints, l_next = (j + 1) % l_points;
			const float l_angle = 0.5f * IM_PI * (l_corner + (float)(j % l_cornerPoints) / (l_cornerPoints - 1));
			const ImVec2 l_middle(l_corner == 0 || l_corner == 3 ? p_max.x - p_rounding : p_min.x + p_rounding, l_corner < 2 ? p_max.y - p_rounding : p_min.y + p_rounding);
			// A bit further down than up, because light comes from above.
			p_drawList->PrimWriteVtx(l_middle + ImVec2(std::cos(l_angle), std::sin(l_angle)) * (p_rounding + l_distance) + ImVec2(0.0f, l_distance * 0.35f), l_uv, l_color);
			if (i < l_rings)
			{
				const unsigned int l_ring = l_first + i * l_points;
				for (const unsigned int l_index : { l_ring + j, l_ring + l_next, l_ring + l_points + l_next, l_ring + j, l_ring + l_points + l_next, l_ring + l_points + j })
				{
					p_drawList->PrimWriteIdx((ImDrawIdx)l_index);
				}
			}
		}
	}
}

void theme::maskCorners(ImDrawList* p_drawList, const ImVec2& p_min, const ImVec2& p_max, float p_rounding, ImU32 p_color)
{
	const int l_steps = 8;
	const ImU32 l_color = ImGui::GetColorU32(p_color);
	const ImDrawListFlags l_flags = p_drawList->Flags;
	for (int i = 0; i < 4; i++)
	{
		const bool l_isRight = i == 1 || i == 2, l_isBottom = i > 1;
		const ImVec2 l_corner(l_isRight ? p_max.x : p_min.x, l_isBottom ? p_max.y : p_min.y);
		const ImVec2 l_middle(l_corner.x + (l_isRight ? -p_rounding : p_rounding), l_corner.y + (l_isBottom ? -p_rounding : p_rounding));
		const float l_start = IM_PI * (1.0f + 0.5f * i);
		const auto l_getPoint = [&](int p_step) {
			const float l_angle = l_start + 0.5f * IM_PI * p_step / l_steps;
			return l_middle + ImVec2(std::cos(l_angle), std::sin(l_angle)) * p_rounding;
		};
		// Smooth edges would leave gaps between the triangles. The line on top makes the curve smooth again.
		p_drawList->Flags &= ~ImDrawListFlags_AntiAliasedFill;
		for (int j = 0; j < l_steps; j++)
		{
			p_drawList->AddTriangleFilled(l_corner, l_getPoint(j), l_getPoint(j + 1), l_color);
		}
		p_drawList->Flags = l_flags;
		p_drawList->PathArcTo(l_middle, p_rounding + 0.25f, l_start, l_start + 0.5f * IM_PI, l_steps);
		p_drawList->PathStroke(l_color, 0, 1.5f);
	}
}

// Two balls that melt into each other, because that is what the app is about.
void theme::drawLogo(ImDrawList* p_drawList, const ImVec2& p_middle, float p_radius)
{
	struct Ball
	{
		ImVec2 m_middle;
		float m_radius;
		ImU32 m_color;
	};
	static const Ball s_balls[2] = { { ImVec2(-0.27f, 0.21f), 0.66f, PINK }, { ImVec2(0.46f, -0.44f), 0.40f, YELLOW } };
	static const int POINTS = 64;
	static ImVec2 s_outline[POINTS];
	static ImU32 s_colors[POINTS];
	static bool s_isReady = false;
	if (!s_isReady)
	{
		// Goes outwards from the middle until the distance to both of them together is 0.
		for (int i = 0; i < POINTS; i++)
		{
			const float l_angle = 2.0f * IM_PI * i / POINTS;
			const ImVec2 l_direction(std::cos(l_angle), std::sin(l_angle));
			float l_part = 0.0f;
			for (float l_reach = 0.0f; l_reach < 2.0f; l_reach += 0.002f)
			{
				float l_distances[2];
				for (int j = 0; j < 2; j++)
				{
					const ImVec2 l_offset = l_direction * l_reach - s_balls[j].m_middle;
					l_distances[j] = std::sqrt(ImLengthSqr(l_offset)) - s_balls[j].m_radius;
				}
				const float l_blend = 0.38f;
				l_part = ImSaturate(0.5f + 0.5f * (l_distances[0] - l_distances[1]) / l_blend);
				if (ImLerp(l_distances[0], l_distances[1], l_part) - l_blend * l_part * (1.0f - l_part) > 0.0f)
				{
					break;
				}
				s_outline[i] = l_direction * l_reach;
			}
			s_colors[i] = mix(s_balls[0].m_color, s_balls[1].m_color, l_part);
		}
		s_isReady = true;
	}

	// A fan around the middle. The points outside of it are transparent, which makes the edge smooth.
	const ImVec2 l_uv = p_drawList->_Data->TexUvWhitePixel;
	const ImDrawIdx l_first = (ImDrawIdx)p_drawList->_VtxCurrentIdx;
	p_drawList->PrimReserve(POINTS * 9, POINTS * 2 + 1);
	p_drawList->PrimWriteVtx(p_middle, l_uv, ImGui::GetColorU32(mix(PINK, YELLOW, 0.35f)));
	for (int i = 0; i < POINTS; i++)
	{
		const ImVec2 l_point = s_outline[i] * p_radius;
		const ImVec2 l_out = l_point * (0.6f * ImInvLength(l_point, 1.0f));
		p_drawList->PrimWriteVtx(p_middle + l_point - l_out, l_uv, ImGui::GetColorU32(s_colors[i]));
		p_drawList->PrimWriteVtx(p_middle + l_point + l_out, l_uv, ImGui::GetColorU32(fade(s_colors[i], 0.0f)));
		const int l_here = 1 + 2 * i, l_next = 1 + 2 * ((i + 1) % POINTS);
		for (int l_index : { 0, l_here, l_next, l_here, l_here + 1, l_next + 1, l_here, l_next + 1, l_next })
		{
			p_drawList->PrimWriteIdx((ImDrawIdx)(l_first + l_index));
		}
	}
	p_drawList->AddCircleFilled(p_middle + ImVec2(-0.50f, -0.02f) * p_radius, 0.13f * p_radius, ImGui::GetColorU32(fade(IM_COL32_WHITE, 0.85f)));
	p_drawList->AddCircleFilled(p_middle + ImVec2(0.36f, -0.58f) * p_radius, 0.08f * p_radius, ImGui::GetColorU32(fade(IM_COL32_WHITE, 0.85f)));
}

void theme::drawBall(ImDrawList* p_drawList, const ImVec2& p_middle, float p_radius, const Material& p_material)
{
	const std::vector<Number>& l_numbers = p_material.getColor().m_numbers;
	const ImU32 l_color = ImGui::ColorConvertFloat4ToU32(ImVec4(ImSaturate(l_numbers[0].get()), ImSaturate(l_numbers[1].get()), ImSaturate(l_numbers[2].get()), 1.0f));
	const ImU32 l_black = rgb(0x0D0A1A), l_white = IM_COL32_WHITE;
	const ImVec2 l_light(-0.32f * p_radius, -0.38f * p_radius);
	const auto l_circle = [&](float p_part, ImU32 p_circleColor) {
		// Circles get smaller towards the side that the light comes from.
		p_drawList->AddCircleFilled(p_middle + l_light * (1.0f - p_part), p_radius * p_part, ImGui::GetColorU32(p_circleColor));
	};
	const int l_steps = 7;
	switch (p_material.m_type->m_kind)
	{
	case MaterialKind::LIGHT:
	case MaterialKind::GLOW:
		for (int i = 3; i > 0; i--)
		{
			p_drawList->AddCircleFilled(p_middle, p_radius * (1.0f + 0.12f * i), ImGui::GetColorU32(fade(l_color, 0.16f)));
		}
		p_drawList->AddCircleFilled(p_middle, p_radius, ImGui::GetColorU32(l_color));
		p_drawList->AddCircleFilled(p_middle, p_radius * 0.6f, ImGui::GetColorU32(mix(l_color, l_white, 0.6f)));
		break;
	case MaterialKind::GLASS:
		p_drawList->AddCircleFilled(p_middle, p_radius, ImGui::GetColorU32(fade(l_color, 0.35f)));
		p_drawList->AddCircle(p_middle, p_radius - 0.75f, ImGui::GetColorU32(fade(mix(l_color, l_white, 0.5f), 0.9f)), 0, 1.5f);
		p_drawList->AddCircleFilled(p_middle - l_light * 1.1f, p_radius * 0.32f, ImGui::GetColorU32(fade(l_white, 0.3f)));
		p_drawList->AddCircleFilled(p_middle + l_light * 1.1f, p_radius * 0.2f, ImGui::GetColorU32(l_white));
		break;
	case MaterialKind::METAL:
		for (int i = 0; i <= l_steps; i++)
		{
			const float l_part = (float)i / l_steps;
			// Metal goes from dark to light and back, like something that mirrors a room.
			l_circle(1.0f - 0.85f * l_part, mix(mix(l_color, l_black, 0.75f), mix(l_color, l_white, 0.35f), 0.5f - 0.5f * std::cos(l_part * 7.5f)));
		}
		p_drawList->AddCircleFilled(p_middle + l_light * 1.1f, p_radius * 0.16f, ImGui::GetColorU32(l_white));
		break;
	default:
		for (int i = 0; i <= l_steps; i++)
		{
			const float l_part = (float)i / l_steps;
			l_circle(1.0f - 0.85f * l_part, mix(mix(l_color, l_black, 0.45f), mix(l_color, l_white, 0.12f), l_part));
		}
		if (p_material.m_type->m_name == "Shiny")
		{
			p_drawList->AddCircleFilled(p_middle + l_light * 1.1f, p_radius * 0.22f, ImGui::GetColorU32(fade(l_white, 0.92f)));
		}
		break;
	}
}

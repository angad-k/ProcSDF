#pragma once
#include <string>
#include <vector>
#include "ImGUI/imgui.h"
#include "GUI/Icons.h"
#include "Scene/Material.h"
#include "Scene/NodeType.h"
#include "Scene/Settings.h"

// How everything looks: colors, fonts, basic widgets and small animations.
// A label is an icon, a text or both, like ICON_PLAY "  Play". What comes after ## isn't shown, but tests can find it.
namespace theme
{
	constexpr ImU32 rgb(unsigned int p_hex)
	{
		return IM_COL32((p_hex >> 16) & 255, (p_hex >> 8) & 255, p_hex & 255, 255);
	}

	const ImU32 BACKGROUND = rgb(0x1B1730); // behind everything
	const ImU32 CANVAS = rgb(0x141024); // behind the nodes
	const ImU32 PANEL = rgb(0x262042); // cards, menus and dialogs
	const ImU32 FIELD = rgb(0x332B57); // what can be clicked or changed
	const ImU32 HOVER = rgb(0x40366B); // the same with the mouse over it
	const ImU32 TEXT = rgb(0xF4F0FF);
	const ImU32 QUIET = rgb(0xB5ABD6); // text that matters less
	const ImU32 PINK = rgb(0xFF6B9D); // the most important button, and what is selected
	const ImU32 YELLOW = rgb(0xFFC857); // what moves by itself
	const ImU32 TEAL = rgb(0x4ECDC4);
	const ImU32 BLUE = rgb(0x5DA9FF);
	const ImU32 GREEN = rgb(0x7ED957);
	const ImU32 ORANGE = rgb(0xFF9F5A);
	const ImU32 PURPLE = rgb(0xB084FF);
	const ImU32 RED = rgb(0xFF5D6C); // problems, and what deletes things
	const ImU32 INK = rgb(0x2A0F1E); // text and icons on the bright colors

	const float FIELD_ROUNDING = 10.0f;
	const float NODE_ROUNDING = 14.0f;
	const float CARD_ROUNDING = 16.0f;
	// The height of buttons and fields.
	const float ROW_SIZE = 34.0f;

	ImU32 mix(ImU32 p_from, ImU32 p_to, float p_part);
	ImU32 fade(ImU32 p_color, float p_opacity);

	// The color and icon that a sort of node has everywhere.
	ImU32 getColor(const NodeType& p_type);
	const char* getIcon(const NodeType& p_type);
	const char* getIcon(MaterialKind p_kind);
	const char* getIcon(const SettingGroup& p_group);

	// Colors and spacing for the widgets of ImGui itself.
	void applyStyle();
	// Call it before every frame.
	void startFrame();

	enum class Font
	{
		REGULAR,
		BOLD,
		SMALL,
		TITLE,
		CODE
	};
	// The scale is how many pixels the screen has for every one that we lay out.
	void loadFonts(float p_pixelScale);
	void pushFont(Font p_font);
	void popFont();

	// Text of any size, for things that can be zoomed. The size is the height of a line. Normal text has TEXT_SIZE.
	const float TEXT_SIZE = 19.0f;
	ImVec2 getTextSize(const std::string& p_text, float p_size = TEXT_SIZE, bool p_isBold = false);
	void drawText(ImDrawList* p_drawList, const ImVec2& p_position, ImU32 p_color, const std::string& p_text, float p_size = TEXT_SIZE, bool p_isBold = false);
	// With its middle at this position.
	void drawTextCentered(ImDrawList* p_drawList, const ImVec2& p_middle, ImU32 p_color, const std::string& p_text, float p_size = TEXT_SIZE, bool p_isBold = false);
	// Leaves out the end of a text that is too wide.
	std::string shorten(const std::string& p_text, float p_width, float p_size = TEXT_SIZE, bool p_isBold = false);

	// Goes to the target smoothly over the next frames, and starts from p_start whenever it wasn't used in the last frame.
	// Give every value that you animate an ID of its own, for instance with ImGui::GetID.
	float animate(ImGuiID p_ID, float p_target, float p_start, float p_speed = 16.0f);
	// The same, but it overshoots a little.
	float spring(ImGuiID p_ID, float p_target, float p_start);
	// The same for values that are kept somewhere else. They are there once they are closer than the precision.
	void approach(float& p_value, float p_target, float p_speed = 16.0f, float p_precision = 0.003f);
	void spring(float& p_value, float& p_velocity, float p_target);
	// For what moves in its own way: asks for one more frame.
	void requestFrame();
	// Whether one of these was still on its way in the last frame.
	bool isAnimating();
	// People can tell their computer that they don't want things to move. Then everything is where it belongs right away.
	void setAnimated(bool p_isAnimated);
	bool isAnimated();

	enum class Look
	{
		NORMAL,
		PRIMARY, // the one that people should notice
		QUIET, // only has a background while the mouse is over it
		DANGER
	};
	// A width of 0 fits the label, and a negative one fills the line except for that much.
	bool button(const std::string& p_label, Look p_look = Look::NORMAL, float p_width = 0.0f);
	// A round button with only an icon. The name and the shortcut appear when the mouse rests on it.
	bool iconButton(const char* p_icon, const std::string& p_name, bool p_isOn = false, const std::string& p_shortcut = "", float p_size = ROW_SIZE);
	// One of a few choices next to each other.
	bool chip(const char* p_icon, const std::string& p_label, bool p_isOn, float p_width = 0.0f);
	// A row with a label and a few choices at its end. Returns the number of the one that is chosen now.
	int options(const std::string& p_label, const std::vector<std::string>& p_options, int p_chosen);
	// A switch that slides. Returns true when it was clicked.
	bool toggle(const std::string& p_ID, bool& p_isOn);
	// Explains the last widget when the mouse rests on it.
	void tooltip(const std::string& p_text);
	void heading(const std::string& p_text);

	// Menus. They open with ImGui::OpenPopup and close like popups of ImGui. Call endMenu only if beginMenu was true.
	bool beginMenu(const char* p_ID, float p_width = 0.0f);
	void endMenu();
	bool menuItem(const char* p_icon, const std::string& p_label, const std::string& p_shortcut = "", ImU32 p_iconColor = QUIET);

	// A card in the middle of the window that has to be closed before anything else can be used. Opens with
	// ImGui::OpenPopup too. People can't close it themselves while p_canClose is false. Call endDialog only if beginDialog
	// was true.
	bool beginDialog(const std::string& p_title, float p_width = 460.0f, bool p_canClose = true);
	void endDialog();

	// A card that opens next to something and points at it. A popup opens with ImGui::OpenPopup and closes when people click
	// somewhere else. Other cards are there for as long as you draw them. Call endCard only if beginCard was true.
	bool beginCard(const char* p_ID, const ImVec2& p_min, const ImVec2& p_max, float p_width, bool p_isPopup = true);
	void endCard();

	// A soft shadow around something, without anything inside of it.
	void drawShadow(ImDrawList* p_drawList, const ImVec2& p_min, const ImVec2& p_max, float p_rounding, float p_size = 18.0f, float p_opacity = 0.35f);
	// Covers the corners of something, for what can't be drawn with round ones.
	void maskCorners(ImDrawList* p_drawList, const ImVec2& p_min, const ImVec2& p_max, float p_rounding, ImU32 p_color);
	// A ball that looks like a material.
	void drawBall(ImDrawList* p_drawList, const ImVec2& p_middle, float p_radius, const Material& p_material);
	void drawLogo(ImDrawList* p_drawList, const ImVec2& p_middle, float p_radius);
}

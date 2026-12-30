#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/Field.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ImGUI/imgui_internal.h"
#include "Common/Timeline.h"
#include "GUI/ColorPicker.h"
#include "GUI/ItemFinder.h"

static const float PADDING = 10.0f;
// The room for the arrow behind a label.
static const float ARROW_SIZE = 24.0f;
// The mouse has to go this far before a click becomes a drag.
static const float DRAG_START = 3.0f;
// Where the mouse can't go any further, the number carries on as if it moved this many pixels per second.
static const float EDGE_SPEED = 300.0f;
// How much slower everything is with Shift.
static const float SLOW = 0.1f;
// The picture shows what someone types after they paused for this many seconds.
static const double TYPING_PAUSE = 0.35;

// There is only one mouse and one keyboard, so one drag and one text are enough for all fields.
struct Drag
{
	ImGuiID m_ID = 0;
	float m_original = 0.0f;
	// Where the mouse was in the last frame.
	float m_mouse = 0.0f;
	bool m_hasMoved = false;
	bool m_isSlow = false;
	// Slow drags also get finer steps, until the mouse is let go.
	bool m_isFine = false;
	// What the number was before the mouse went this far. It has more digits than the one that people see.
	float m_start = 0.0f;
	float m_distance = 0.0f;
	float m_exact = 0.0f;
};
static Drag s_drag;

struct Typing
{
	ImGuiID m_ID = 0;
	float m_original = 0.0f;
	std::string m_originalText;
	char m_text[32] = {};
	// What was turned into the number last.
	std::string m_appliedText;
	double m_lastChange = 0.0;
};
static Typing s_typing;

static bool s_isInUse = false;

// NUMBERS

static std::string toDigits(float p_value, int p_decimals)
{
	char l_text[64];
	snprintf(l_text, sizeof(l_text), "%.*f", p_decimals, p_value);
	std::string l_digits = l_text;
	if (l_digits.find('.') != std::string::npos)
	{
		l_digits.erase(l_digits.find_last_not_of('0') + 1);
		if (l_digits.back() == '.')
		{
			l_digits.pop_back();
		}
	}
	return l_digits == "-0" ? "0" : l_digits;
}

static int getDecimals(float p_value, const field::Format& p_format)
{
	const float l_size = std::fabs(p_value);
	if (p_format.m_isWhole || l_size >= 1000.0f)
	{
		return 0;
	}
	if (l_size >= 100.0f)
	{
		return 1;
	}
	return l_size >= 0.1f || l_size == 0.0f ? 2 : l_size >= 0.01f ? 3 : 4;
}

static std::string finishText(std::string p_digits, const field::Format& p_format)
{
	if (p_digits[0] == '-')
	{
		// The real minus sign is as wide as a digit.
		p_digits.replace(0, 1, "\xe2\x88\x92");
	}
	return p_digits + p_format.m_unit;
}

std::string field::toText(float p_value, const Format& p_format)
{
	return finishText(toDigits(p_value, getDecimals(p_value, p_format)), p_format);
}

// For a number that moves. Its digits don't come and go, because it would jitter.
static std::string toSteadyText(float p_value, const Motion& p_motion, const field::Format& p_format)
{
	const float l_size = std::max(std::fabs(p_motion.m_from), std::fabs(p_motion.m_to));
	const int l_decimals = p_format.m_isWhole || !p_format.m_unit.empty() || l_size >= 100.0f ? 0 : l_size >= 10.0f ? 1 : 2;
	char l_text[64];
	snprintf(l_text, sizeof(l_text), "%.*f", l_decimals, p_value);
	std::string l_digits = l_text;
	if (l_digits.find_first_not_of("-0.") == std::string::npos)
	{
		// There is no minus 0.
		l_digits.erase(0, l_digits.find('0'));
	}
	return finishText(l_digits, p_format);
}

field::Format field::getFormat(const Parameter& p_parameter)
{
	Format l_format;
	l_format.m_speed = p_parameter.m_speed;
	l_format.m_min = p_parameter.m_min;
	l_format.m_max = p_parameter.m_max;
	l_format.m_unit = p_parameter.m_type == Parameter::Type::ANGLE ? "\xc2\xb0" : "";
	l_format.m_isWhole = p_parameter.m_type == Parameter::Type::WHOLE;
	return l_format;
}

static bool hasLimits(const field::Format& p_format)
{
	return p_format.m_min < p_format.m_max;
}

static float applyLimits(float p_value, const field::Format& p_format)
{
	const float l_value = p_format.m_isWhole ? std::round(p_value) : p_value;
	return hasLimits(p_format) ? ImClamp(l_value, p_format.m_min, p_format.m_max) : l_value;
}

// Some limits are only there to keep people from breaking things. A radius can be up to 1000, but as a slider that would
// always look empty.
static bool isSlider(const field::Format& p_format)
{
	return p_format.m_canSlide && hasLimits(p_format) && (p_format.m_isWhole || p_format.m_max - p_format.m_min <= 2000.0f * p_format.m_speed);
}

// A slider for a wide range has more room for small numbers.
static float getCurve(const field::Format& p_format)
{
	return p_format.m_min >= 0.0f && p_format.m_max - p_format.m_min > 600.0f * p_format.m_speed ? 3.0f : 1.0f;
}

// Where a number is on its slider, from 0 to 1, and back.
static float toPosition(float p_value, const field::Format& p_format)
{
	return std::pow(ImSaturate((p_value - p_format.m_min) / (p_format.m_max - p_format.m_min)), 1.0f / getCurve(p_format));
}
static float fromPosition(float p_position, const field::Format& p_format)
{
	return p_format.m_min + (p_format.m_max - p_format.m_min) * std::pow(ImSaturate(p_position), getCurve(p_format));
}

// The closest of 0.01, 0.1, 1, 10 and so on.
static double getStep(float p_size)
{
	return std::pow(10.0, std::round(std::log10(std::max(p_size, 1e-4f))));
}

// Without limits, a drag starts out precise and covers more the further it goes. The second one is the way back.
static float accelerate(float p_distance)
{
	return p_distance * (1.0f + std::fabs(p_distance) / 250.0f);
}
static float decelerate(float p_result)
{
	return std::copysign(125.0f * (std::sqrt(1.0f + std::fabs(p_result) / 62.5f) - 1.0f), p_result);
}

// DRAGGING

// What the number is after the mouse went some way further. The distance doesn't grow past the limits, so that going
// back works at once. The room is what has to stay free at the end.
static float dragNumber(float p_move, float p_width, const field::Format& p_format, float p_room)
{
	s_drag.m_distance += p_move * (s_drag.m_isSlow ? SLOW : 1.0f);
	const float l_highest = std::max(p_format.m_max - p_room, p_format.m_min);
	float l_speed = p_format.m_speed;
	if (isSlider(p_format))
	{
		const float l_start = toPosition(s_drag.m_start, p_format);
		const float l_position = ImClamp(l_start + s_drag.m_distance / p_width, 0.0f, toPosition(l_highest, p_format));
		s_drag.m_distance = (l_position - l_start) * p_width;
		s_drag.m_exact = fromPosition(l_position, p_format);
		const float l_nextPosition = l_position > 0.5f ? l_position - 1.0f / p_width : l_position + 1.0f / p_width;
		l_speed = std::max(l_speed, std::fabs(fromPosition(l_nextPosition, p_format) - s_drag.m_exact));
	}
	else
	{
		// Big numbers change faster, but the angle of something that already turned a few times doesn't.
		if (p_format.m_unit.empty())
		{
			l_speed = std::max(l_speed, 0.005f * std::fabs(s_drag.m_start));
		}
		s_drag.m_exact = s_drag.m_start + l_speed * accelerate(s_drag.m_distance);
		if (hasLimits(p_format) && s_drag.m_exact != ImClamp(s_drag.m_exact, p_format.m_min, l_highest))
		{
			s_drag.m_exact = ImClamp(s_drag.m_exact, p_format.m_min, l_highest);
			s_drag.m_distance = decelerate((s_drag.m_exact - s_drag.m_start) / l_speed);
		}
	}

	double l_step = getStep(l_speed) * (s_drag.m_isFine ? SLOW : 1.0f);
	if (p_format.m_isWhole)
	{
		l_step = std::max(l_step, 1.0);
	}
	if (std::fabs(s_drag.m_exact - s_drag.m_original) < 0.5 * l_step)
	{
		return s_drag.m_original;
	}
	const float l_value = applyLimits((float)(std::round(s_drag.m_exact / l_step) * l_step), p_format);
	return hasLimits(p_format) ? std::min(l_value, l_highest) : l_value;
}

// Call it for as long as the mouse is held down on a field.
static void updateDrag(float p_width, const field::Format& p_format, float& p_value, float p_room = 0.0f)
{
	const ImGuiIO& l_io = ImGui::GetIO();
	if (GImGui->ActiveIdIsJustActivated)
	{
		s_drag = Drag();
		s_drag.m_ID = GImGui->ActiveId;
		s_drag.m_original = s_drag.m_start = s_drag.m_exact = p_value;
		s_drag.m_mouse = l_io.MouseClickedPos[ImGuiMouseButton_Left].x;
	}
	// The mouse has no position for a moment when it leaves the window.
	if (!ImGui::IsMousePosValid())
	{
		return;
	}
	float l_move = l_io.MousePos.x - s_drag.m_mouse;
	if (!s_drag.m_hasMoved && std::fabs(l_move) < DRAG_START)
	{
		return;
	}
	s_drag.m_mouse = l_io.MousePos.x;
	if (!s_drag.m_hasMoved)
	{
		s_drag.m_hasMoved = true;
		l_move = 0.0f;
	}
	if (l_io.KeyShift != s_drag.m_isSlow)
	{
		s_drag.m_isSlow = l_io.KeyShift;
		s_drag.m_isFine |= l_io.KeyShift;
		s_drag.m_start = s_drag.m_exact;
		s_drag.m_distance = 0.0f;
	}

	const float l_side = l_io.MousePos.x <= 1.0f ? -1.0f : l_io.MousePos.x >= l_io.DisplaySize.x - 2.0f ? 1.0f : 0.0f;
	const bool l_isOutside = l_io.MousePos.x < -1.0f || l_io.MousePos.x > l_io.DisplaySize.x;
	if (l_side != 0.0f && !l_isOutside && l_move * l_side >= 0.0f)
	{
		l_move += l_side * EDGE_SPEED * std::min(l_io.DeltaTime, 0.1f);
	}

	p_value = dragNumber(l_move, p_width, p_format, p_room);
	if (ImGui::IsKeyPressed(ImGuiKey_Escape))
	{
		p_value = s_drag.m_original;
		ImGui::ClearActiveID();
	}
}

// The same for a number that moves. Both ends go along, and time stands still so that people see what they do.
static void dragMotion(float p_width, const field::Format& p_format, float& p_value, Motion& p_motion)
{
	static float s_value, s_lowest, s_dragged;
	static Motion s_motion;
	if (GImGui->ActiveIdIsJustActivated)
	{
		s_value = p_value;
		s_motion = p_motion;
		s_dragged = s_lowest = std::min(p_motion.m_from, p_motion.m_to);
	}
	updateDrag(p_width, p_format, s_dragged, std::fabs(s_motion.m_to - s_motion.m_from));
	const double l_change = (double)s_dragged - s_lowest;
	const auto l_move = [l_change](float p_number) {
		// Without this, 0.91 - 0.7 would be 0.2100000381.
		return l_change == 0.0 ? p_number : (float)(std::round((p_number + l_change) * 1e5) / 1e5);
	};
	p_motion.m_from = l_move(s_motion.m_from);
	p_motion.m_to = l_move(s_motion.m_to);
	p_value = l_change == 0.0 ? s_value : applyLimits(l_move(s_value), p_format);
	Timeline::hold();
}

// TYPING

// Reads a number, or something short to calculate like 1/3 or 2+0.5.
static bool readNumber(const char* p_text, float& p_value)
{
	double l_sum = 0.0, l_part = 0.0;
	char l_sign = '+';
	const char* l_text = p_text;
	while (true)
	{
		char* l_rest = nullptr;
		const double l_number = std::strtod(l_text, &l_rest);
		if (l_rest == l_text)
		{
			break;
		}
		if (l_sign == '*' || l_sign == '/')
		{
			l_part = l_sign == '*' ? l_part * l_number : l_part / l_number;
		}
		else
		{
			l_sum += l_part;
			l_part = l_number;
		}
		// The next number can have its own plus or minus.
		l_sign = *l_rest;
		l_text = l_sign == '*' || l_sign == '/' ? l_rest + 1 : l_rest;
	}
	if (l_text == p_text || !std::isfinite(l_sum + l_part))
	{
		return false;
	}
	p_value = (float)ImClamp(l_sum + l_part, -1e9, 1e9);
	return true;
}

static void startTyping(ImGuiID p_ID, float p_value)
{
	s_typing = Typing();
	s_typing.m_ID = p_ID;
	s_typing.m_original = p_value;
	s_typing.m_originalText = s_typing.m_appliedText = toDigits(p_value, 5);
	snprintf(s_typing.m_text, sizeof(s_typing.m_text), "%s", s_typing.m_originalText.c_str());
	// This makes the text field of ImGui take over in this frame.
	GImGui->NavActivateId = GImGui->NavActivateInputId = p_ID;
	GImGui->NavActivateFlags = ImGuiActivateFlags_PreferInput;
}

static bool applyTyping(const field::Format& p_format, float& p_value)
{
	if (s_typing.m_appliedText == s_typing.m_text)
	{
		return false;
	}
	s_typing.m_appliedText = s_typing.m_text;
	const float l_before = p_value;
	float l_typed;
	p_value = s_typing.m_originalText != s_typing.m_text && readNumber(s_typing.m_text, l_typed) ? applyLimits(l_typed, p_format) : s_typing.m_original;
	return p_value != l_before;
}

static int onTyping(ImGuiInputTextCallbackData* p_data)
{
	if (p_data->EventFlag == ImGuiInputTextFlags_CallbackCharFilter)
	{
		if (p_data->EventChar == ',')
		{
			p_data->EventChar = '.';
		}
		else if (p_data->EventChar == 0x2212)
		{
			// The minus sign that numbers are shown with.
			p_data->EventChar = '-';
		}
		return p_data->EventChar < 128 && std::strchr("0123456789.+-*/eE", p_data->EventChar) ? 0 : 1;
	}

	// The arrows up and down.
	const field::Format& l_format = *(const field::Format*)p_data->UserData;
	float l_value;
	if (readNumber(p_data->Buf, l_value))
	{
		const bool l_isBig = l_format.m_isWhole || !l_format.m_unit.empty();
		const double l_step = (l_isBig ? 1.0 : 10.0 * getStep(l_format.m_speed)) * (ImGui::GetIO().KeyShift && !l_format.m_isWhole ? SLOW : 1.0f);
		const double l_next = (std::round(l_value / l_step) + (p_data->EventKey == ImGuiKey_UpArrow ? 1.0 : -1.0)) * l_step;
		p_data->DeleteChars(0, p_data->BufTextLen);
		p_data->InsertChars(0, toDigits(applyLimits((float)l_next, l_format), 5).c_str());
		p_data->SelectAll();
		s_typing.m_lastChange = -TYPING_PAUSE;
	}
	return 0;
}

// The text field that takes the place of the number. Returns whether the number changed.
static bool drawTyping(const ImRect& p_rect, ImGuiID p_ID, const std::string& p_label, const field::Format& p_format, float& p_value)
{
	ImGuiContext& l_context = *GImGui;
	const bool l_isNew = l_context.TempInputId != p_ID;
	if (l_isNew)
	{
		ImGui::ClearActiveID();
	}
	theme::pushFont(theme::Font::BOLD);
	ImGui::PushStyleColor(ImGuiCol_FrameBg, theme::BACKGROUND);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, theme::FIELD_ROUNDING - 3.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, (p_rect.GetHeight() - theme::TEXT_SIZE) * 0.5f));
	l_context.CurrentWindow->DC.CursorPos = p_rect.Min;
	const std::string l_textBefore = s_typing.m_text;
	const ImGuiInputTextFlags l_flags = ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CallbackCharFilter | ImGuiInputTextFlags_CallbackHistory
		| (int)ImGuiInputTextFlags_MergedItem | (int)ImGuiInputTextFlags_NoMarkEdited;
	ImGui::InputTextEx(p_label.c_str(), nullptr, s_typing.m_text, IM_ARRAYSIZE(s_typing.m_text), p_rect.GetSize(), l_flags, onTyping, (void*)&p_format);
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor();
	theme::popFont();
	if (l_isNew)
	{
		l_context.TempInputId = l_context.ActiveId;
	}

	const double l_now = ImGui::GetTime();
	if (l_textBefore != s_typing.m_text)
	{
		// The arrows don't have to wait.
		s_typing.m_lastChange = s_typing.m_lastChange < 0.0 ? 0.0 : l_now;
	}
	// Whoever goes for the mouse or for the next field is done, and this one may not be drawn again after that.
	const bool l_isDone = l_context.ActiveId != p_ID;
	const bool l_isLeaving = ImGui::IsKeyPressed(ImGuiKey_Tab) || l_context.IO.MouseDelta.x != 0.0f || l_context.IO.MouseDelta.y != 0.0f;
	const bool l_mustApply = l_isDone || l_isLeaving || l_now - s_typing.m_lastChange > TYPING_PAUSE;
	const bool l_hasChanged = l_mustApply && applyTyping(p_format, p_value);
	if (l_isDone)
	{
		s_typing.m_ID = 0;
	}
	return l_hasChanged;
}

// PARTS OF FIELDS

// The next field in the layout.
static ImRect getNextRect(float p_width, float p_height = theme::ROW_SIZE)
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const float l_width = p_width > 0.0f ? p_width : std::max(ImGui::GetContentRegionAvail().x + p_width, 40.0f);
	return ImRect(l_corner, l_corner + ImVec2(l_width, p_height));
}

static std::string getVisible(const std::string& p_label)
{
	return p_label.substr(0, p_label.find("##"));
}

static std::string getName(const std::string& p_label)
{
	const size_t l_hashes = p_label.find("##");
	return l_hashes == std::string::npos ? p_label : p_label.substr(l_hashes + 2);
}

// A small button inside of a field. These have to come before the field itself, because the first one gets the mouse.
struct SmallButton
{
	ImVec2 m_middle;
	float m_hover = 0.0f;
	bool m_isHeld = false;
	bool m_isPressed = false;
	float m_opacity = 0.0f;

	void draw(ImDrawList* p_drawList, const char* p_icon, float p_size) const
	{
		if (m_opacity > 0.0f)
		{
			p_drawList->AddCircleFilled(m_middle, 11.0f, ImGui::GetColorU32(theme::fade(theme::TEXT, 0.12f * m_hover)));
			theme::drawTextCentered(p_drawList, m_middle, theme::fade(theme::mix(theme::QUIET, theme::TEXT, m_hover), m_opacity), p_icon, p_size);
		}
	}
};

static SmallButton placeButton(const ImVec2& p_middle, const std::string& p_name, const std::string& p_tooltip = "", ImGuiButtonFlags p_flags = 0)
{
	SmallButton l_button;
	l_button.m_middle = p_middle;
	const ImGuiID l_ID = ImGui::GetID(p_name.c_str());
	const ImRect l_rect(p_middle - ImVec2(12.0f, 12.0f), p_middle + ImVec2(12.0f, 12.0f));
	if (ImGui::ItemAdd(l_rect, l_ID))
	{
		bool l_isHovered;
		l_button.m_opacity = 1.0f;
		l_button.m_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_button.m_isHeld, p_flags);
		l_button.m_hover = theme::animate(l_ID, l_isHovered ? 1.0f : 0.0f, 0.0f);
		ItemFinder::add(p_name, l_rect.Min, l_rect.Max);
		theme::tooltip(p_tooltip);
	}
	return l_button;
}

// A label, and the arrow that comes after it when there is something to bring back. It only appears in the row where the
// mouse is, because most things in a finished scene are different from how they started.
struct Label
{
	std::string m_text;
	// Where the label ends, arrow included.
	float m_end = 0.0f;
	SmallButton m_arrow;

	void draw(ImDrawList* p_drawList, const ImRect& p_rect, ImU32 p_color) const
	{
		const float l_end = m_end - ARROW_SIZE * m_arrow.m_opacity;
		ImGui::PushStyleColor(ImGuiCol_Text, p_color);
		theme::pushFont(theme::Font::REGULAR);
		ImGui::RenderTextEllipsis(p_drawList, ImVec2(p_rect.Min.x + PADDING, p_rect.GetCenter().y - theme::TEXT_SIZE * 0.5f),
			ImVec2(l_end, p_rect.Max.y), l_end, l_end, m_text.c_str(), nullptr, nullptr);
		theme::popFont();
		ImGui::PopStyleColor();
		m_arrow.draw(p_drawList, ICON_ARROW_U_UP_LEFT, 16.0f);
	}
};

static Label placeLabel(const ImRect& p_rect, const std::string& p_label, const std::string& p_original, float p_maximumEnd)
{
	Label l_label;
	l_label.m_text = getVisible(p_label);
	const std::string l_arrowName = "Reset " + getName(p_label);
	const bool l_isInUse = ImGui::GetActiveID() != 0 && ImGui::GetActiveID() == ImGui::GetID(l_arrowName.c_str());
	const bool l_isNeeded = !p_original.empty() && (l_isInUse || (!ImGui::IsAnyItemActive() && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(p_rect.Min, p_rect.Max)));
	const float l_opacity = theme::animate(ImGui::GetID("arrow"), l_isNeeded ? 1.0f : 0.0f, 0.0f);
	const float l_end = p_rect.Min.x + PADDING + theme::getTextSize(l_label.m_text).x + 1.0f + ARROW_SIZE * l_opacity;
	l_label.m_end = std::min(l_end, p_maximumEnd);
	if (l_isNeeded)
	{
		l_label.m_arrow = placeButton(ImVec2(l_label.m_end - 11.0f, p_rect.GetCenter().y), l_arrowName, "Back to " + p_original);
	}
	l_label.m_arrow.m_opacity = l_opacity;
	return l_label;
}

// Only over the label, so that it isn't in the way of someone who changes the value.
static void explain(const ImRect& p_rect, const Label& p_label, const std::string& p_description, bool p_isHovered)
{
	if (p_isHovered && ImGui::GetIO().MousePos.x < std::max(p_label.m_end + 8.0f, p_rect.Min.x + p_rect.GetWidth() * 0.4f) && !ImGui::IsAnyItemActive())
	{
		theme::tooltip(p_description);
	}
}

// A thin line at the bottom of a field, with a bright part and a dot that shows how far along something is.
static void drawTrack(ImDrawList* p_drawList, const ImRect& p_rect, float p_from, float p_to, float p_dot, float p_dotRadius, ImU32 p_color, ImU32 p_dotColor)
{
	const float l_start = p_rect.Min.x + PADDING, l_width = p_rect.GetWidth() - 2.0f * PADDING, l_y = p_rect.Max.y - 5.0f;
	const auto l_line = [&](float p_lineFrom, float p_lineTo, ImU32 p_lineColor) {
		p_drawList->AddRectFilled(ImVec2(l_start + l_width * p_lineFrom, l_y - 1.5f), ImVec2(l_start + l_width * p_lineTo, l_y + 1.5f), ImGui::GetColorU32(p_lineColor), 1.5f);
	};
	l_line(0.0f, 1.0f, theme::fade(p_color, 0.2f));
	l_line(p_from, p_to, p_color);
	p_drawList->AddCircleFilled(ImVec2(l_start + l_width * ImSaturate(p_dot), l_y), p_dotRadius, ImGui::GetColorU32(p_dotColor));
}

static void drawNumberTrack(ImDrawList* p_drawList, const ImRect& p_rect, float p_value, const Motion* p_motion, const field::Format& p_format, float p_hover)
{
	if (!p_motion)
	{
		if (isSlider(p_format))
		{
			const float l_position = toPosition(p_value, p_format);
			drawTrack(p_drawList, p_rect, 0.0f, l_position, l_position, 2.5f + 2.0f * p_hover, theme::PURPLE, theme::mix(theme::PURPLE, theme::TEXT, 0.6f * p_hover));
		}
		return;
	}
	const float l_lowest = std::min(p_motion->m_from, p_motion->m_to), l_highest = std::max(p_motion->m_from, p_motion->m_to);
	if (isSlider(p_format))
	{
		drawTrack(p_drawList, p_rect, toPosition(l_lowest, p_format), toPosition(l_highest, p_format), toPosition(p_value, p_format), 4.0f, theme::fade(theme::YELLOW, 0.55f), theme::YELLOW);
	}
	else
	{
		drawTrack(p_drawList, p_rect, 0.0f, 1.0f, l_highest > l_lowest ? (p_value - l_lowest) / (l_highest - l_lowest) : 0.0f, 4.0f, theme::fade(theme::YELLOW, 0.55f), theme::YELLOW);
	}
}

// FIELDS

// How much the buttons of a whole number change it: 1, or 10 when it has three digits.
static float getButtonStep(float p_value)
{
	return std::max((float)std::pow(10.0, std::floor(std::log10(std::max(p_value, 1.0f)) + 1e-4f) - 1.0), 1.0f);
}

static field::Event drawNumber(const std::string& p_label, float& p_value, Motion* p_motion, const field::Format& p_format, const field::Options& p_options)
{
	using field::Event;
	s_isInUse = false;
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return Event::NONE;
	}
	// ImGui would write a label without the ## next to the text field.
	const std::string l_hiddenLabel = "##" + p_label;
	const ImGuiID l_ID = l_window->GetID(l_hiddenLabel.c_str());
	const ImRect l_rect = getNextRect(p_options.m_width);
	const float l_middle = l_rect.GetCenter().y;
	const bool l_hasSteps = p_format.m_isWhole && !p_motion;
	const float l_before = p_value;
	Event l_event = Event::NONE;

	const float l_shown = p_motion ? p_motion->getValue(Timeline::getMoment()) : p_value;
	std::string l_text = p_motion ? toSteadyText(l_shown, *p_motion, p_format) : field::toText(p_value, p_format);
	const float l_textWidth = theme::getTextSize(l_text, theme::TEXT_SIZE, true).x;
	// The buttons stay where they are while the number gets another digit.
	const float l_valueWidth = l_hasSteps ? std::max(l_textWidth, 26.0f) + 58.0f : l_textWidth + PADDING;

	// The small buttons.
	ImGui::PushOverrideID(l_ID);
	const Label l_label = placeLabel(l_rect, p_label, p_options.m_original, l_rect.Max.x - l_valueWidth - 4.0f);
	SmallButton l_less, l_more;
	if (l_hasSteps)
	{
		l_less = placeButton(ImVec2(l_rect.Max.x - l_valueWidth + 14.0f, l_middle), "Less " + getName(p_label), "", ImGuiButtonFlags_Repeat);
		l_more = placeButton(ImVec2(l_rect.Max.x - 18.0f, l_middle), "More " + getName(p_label), "", ImGuiButtonFlags_Repeat);
	}
	ImGui::PopID();
	if (l_label.m_arrow.m_isPressed)
	{
		l_event = Event::RESET;
	}
	else if (l_label.m_arrow.m_isHeld && std::fabs(ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f).x) >= DRAG_START)
	{
		// In a narrow field the arrow is in the middle, and drags can start there as well.
		ImGui::SetActiveID(l_ID, l_window);
		GImGui->ActiveIdMouseButton = ImGuiMouseButton_Left;
	}
	if (l_less.m_isPressed)
	{
		const float l_step = getButtonStep(p_value - 1.0f);
		p_value = applyLimits((std::ceil(p_value / l_step) - 1.0f) * l_step, p_format);
	}
	if (l_more.m_isPressed)
	{
		const float l_step = getButtonStep(p_value);
		p_value = applyLimits((std::floor(p_value / l_step) + 1.0f) * l_step, p_format);
	}

	// The field. Tab goes from one to the next while someone types.
	const bool l_wasTyping = ImGui::TempInputIsActive(l_ID);
	if (!ImGui::ItemAdd(l_rect, l_ID, nullptr, GImGui->ActiveId != 0 && !p_motion ? ImGuiItemFlags_Inputable : 0))
	{
		ImGui::ItemSize(l_rect.GetSize());
		return l_event;
	}
	const bool l_isTabbedInto = GImGui->NavActivateInputId == l_ID;
	bool l_isHovered = false, l_isHeld = false, l_isTyping = l_wasTyping;
	if (!l_wasTyping)
	{
		if (s_typing.m_ID == l_ID)
		{
			// Someone clicked on something else.
			applyTyping(p_format, p_value);
			s_typing.m_ID = 0;
		}
		const bool l_isClicked = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld);
		if (l_isHeld)
		{
			const float l_width = l_rect.GetWidth() - 2.0f * PADDING;
			if (p_motion)
			{
				dragMotion(l_width, p_format, p_value, *p_motion);
			}
			else
			{
				updateDrag(l_width, p_format, p_value);
			}
		}
		else if ((l_isClicked && !s_drag.m_hasMoved) || l_isTabbedInto)
		{
			if (p_motion)
			{
				l_event = Event::CLICKED;
			}
			else
			{
				startTyping(l_ID, p_value);
				l_isTyping = true;
			}
		}
		if (l_isHovered || l_isHeld)
		{
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
		}
		explain(l_rect, l_label, p_options.m_description, l_isHovered);
	}

	const float l_hover = theme::animate(l_ID, l_isHovered || l_isHeld ? 1.0f : 0.0f, 0.0f);
	ImDrawList* l_drawList = l_window->DrawList;
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::mix(theme::FIELD, theme::HOVER, l_hover)), theme::FIELD_ROUNDING);
	if (!l_isTyping)
	{
		drawNumberTrack(l_drawList, l_rect, p_motion ? l_shown : p_value, p_motion, p_format, l_hover);
	}
	l_label.draw(l_drawList, l_rect, p_options.m_labelColor);

	if (l_isTyping)
	{
		const bool l_isNarrow = l_rect.GetWidth() < 140.0f;
		const float l_start = l_isNarrow ? l_rect.Min.x + 4.0f : std::max(l_label.m_end + 6.0f, l_rect.Max.x - 110.0f);
		drawTyping(ImRect(l_start, l_rect.Min.y + 4.0f, l_rect.Max.x - 4.0f, l_rect.Max.y - 4.0f), l_ID, l_hiddenLabel, p_format, p_value);
	}
	else
	{
		if (l_isHeld && s_drag.m_isFine && !p_motion)
		{
			// One more digit, so that people can see what they are doing.
			l_text = finishText(toDigits(p_value, getDecimals(p_value, p_format) + (p_format.m_isWhole ? 0 : 1)), p_format);
		}
		else if (p_value != l_before && !p_motion)
		{
			l_text = field::toText(p_value, p_format);
		}
		const ImU32 l_color = p_motion ? theme::YELLOW : theme::TEXT;
		if (l_hasSteps)
		{
			l_less.draw(l_drawList, ICON_MINUS, 15.0f);
			l_more.draw(l_drawList, ICON_PLUS, 15.0f);
			theme::drawTextCentered(l_drawList, ImVec2((l_less.m_middle.x + l_more.m_middle.x) * 0.5f, l_middle), l_color, l_text, theme::TEXT_SIZE, true);
		}
		else
		{
			// Long numbers get smaller in narrow fields.
			const float l_available = l_rect.Max.x - PADDING - l_label.m_end - 4.0f;
			const float l_width = theme::getTextSize(l_text, theme::TEXT_SIZE, true).x;
			const float l_size = theme::TEXT_SIZE * std::min(l_available / l_width, 1.0f);
			theme::drawText(l_drawList, ImVec2(l_rect.Max.x - PADDING - std::min(l_width, l_available), l_middle - l_size * 0.5f), l_color, l_text, l_size, true);
		}
	}
	ItemFinder::add(p_label, l_rect.Min, l_rect.Max);

	l_window->DC.CursorPos = l_rect.Min;
	ImGui::ItemSize(l_rect.GetSize());
	if (p_value != l_before && l_event != Event::RESET)
	{
		ImGui::MarkItemEdited(l_ID);
		l_event = Event::CHANGED;
	}
	s_isInUse = l_isHeld || l_isTyping;
	return l_event;
}

field::Event field::number(const std::string& p_label, float& p_value, const Format& p_format, const Options& p_options)
{
	return drawNumber(p_label, p_value, nullptr, p_format, p_options);
}

field::Event field::number(const std::string& p_label, Number& p_number, const Format& p_format, const Options& p_options)
{
	return drawNumber(p_label, p_number.m_value, p_number.isMoving() ? &p_number.m_motion : nullptr, p_format, p_options);
}

bool field::isDragging()
{
	return s_drag.m_ID != 0 && s_drag.m_ID == GImGui->ActiveId;
}

bool field::isInUse()
{
	return s_isInUse;
}

field::Event field::color(const std::string& p_label, float* p_color, const Options& p_options)
{
	s_isInUse = false;
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return Event::NONE;
	}
	const ImGuiID l_ID = l_window->GetID(p_label.c_str());
	const ImRect l_rect = getNextRect(p_options.m_width);
	const float l_swatchWidth = std::max(l_rect.GetWidth() * 0.36f, 40.0f);
	ImGui::PushOverrideID(l_ID);
	const Label l_label = placeLabel(l_rect, p_label, p_options.m_original, l_rect.Max.x - l_swatchWidth - 8.0f);
	ImGui::ItemSize(l_rect.GetSize());
	Event l_event = l_label.m_arrow.m_isPressed ? Event::RESET : Event::NONE;
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		ImGui::PopID();
		return l_event;
	}
	bool l_isHovered, l_isHeld;
	if (ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld))
	{
		if (p_options.m_isMoving)
		{
			l_event = Event::CLICKED;
		}
		else
		{
			ImGui::OpenPopup("Colors");
		}
	}
	explain(l_rect, l_label, p_options.m_description, l_isHovered);
	ItemFinder::add(p_label, l_rect.Min, l_rect.Max);

	const bool l_isOpen = ImGui::IsPopupOpen("Colors");
	s_isInUse = l_isOpen;
	const float l_hover = theme::animate(l_ID, l_isHovered || l_isOpen ? 1.0f : 0.0f, 0.0f);
	ImDrawList* l_drawList = l_window->DrawList;
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::mix(theme::FIELD, theme::HOVER, l_hover)), theme::FIELD_ROUNDING);
	if (p_options.m_isMoving)
	{
		drawTrack(l_drawList, ImRect(l_rect.Min, ImVec2(l_rect.Max.x - l_swatchWidth, l_rect.Max.y)), 0.0f, 1.0f, p_options.m_progress, 4.0f, theme::fade(theme::YELLOW, 0.55f), theme::YELLOW);
	}
	l_label.draw(l_drawList, l_rect, p_options.m_labelColor);
	const ImRect l_swatch(l_rect.Max.x - l_swatchWidth - 5.0f, l_rect.Min.y + 5.0f, l_rect.Max.x - 5.0f, l_rect.Max.y - 5.0f);
	l_drawList->AddRectFilled(l_swatch.Min, l_swatch.Max, ImGui::GetColorU32(ColorPicker::toColor(p_color)), theme::FIELD_ROUNDING - 3.0f);
	l_drawList->AddRect(l_swatch.Min, l_swatch.Max, ImGui::GetColorU32(theme::fade(theme::TEXT, 0.12f + 0.5f * l_hover)), theme::FIELD_ROUNDING - 3.0f, 0, 1.5f);

	if (ColorPicker::draw("Colors", l_rect.Min, l_rect.Max, p_color))
	{
		l_event = Event::CHANGED;
	}
	ImGui::PopID();
	return l_event;
}

field::Event field::label(const std::string& p_label, float p_height, const Options& p_options)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return Event::NONE;
	}
	const ImGuiID l_ID = l_window->GetID(p_label.c_str());
	const ImRect l_rect = getNextRect(p_options.m_width, p_height);
	ImGui::PushOverrideID(l_ID);
	const Label l_label = placeLabel(l_rect, p_label, p_options.m_original, l_rect.Max.x);
	ImGui::PopID();
	ImGui::ItemSize(l_rect.GetSize());
	Event l_event = l_label.m_arrow.m_isPressed ? Event::RESET : Event::NONE;
	if (ImGui::ItemAdd(l_rect, l_ID))
	{
		bool l_isHovered, l_isHeld;
		if (ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld))
		{
			l_event = Event::CLICKED;
		}
		explain(l_rect, l_label, p_options.m_description, l_isHovered);
		l_label.draw(l_window->DrawList, l_rect, p_options.m_labelColor);
		ItemFinder::add(p_label, l_rect.Min, l_rect.Max);
	}
	return l_event;
}
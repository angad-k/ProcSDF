#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/MotionCard.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "ImGUI/imgui_internal.h"
#include "Common/MotionMaker.h"
#include "Common/Music.h"
#include "Common/Timeline.h"
#include "GUI/ColorPicker.h"
#include "GUI/Field.h"
#include "GUI/ItemFinder.h"
#include "GUI/Theme.h"
#include "Scene/Scene.h"

typedef MotionMaker::Choice Choice;

static const float FULL_TURN = 6.28318531f;
static const float WIDTH = 258.0f;
static const float GAP = 6.0f;
static const char* const AXES[3] = { "x", "y", "z" };

struct Card
{
	// The parameter that it is open for.
	ImGuiID m_ID = 0;
	// The number that it is open for. See MotionMaker.
	int m_index = 0;
	// Until someone chooses an axis, every choice takes the one where it looks best.
	bool m_isAxisChosen = false;
	// It closes when its parameter isn't on the screen any more.
	int m_lastFrame = 0;
	// How the numbers moved before someone tried something else, for when they come back to it.
	std::map<std::pair<int, Choice>, std::map<int, Motion>> m_before;
	// Which end someone is changing: 0 for from, 1 for to, and -1 for none.
	int m_heldEnd = -1;
	// Moves the dots of the choices.
	float m_clock = 0.0f;
	// How far the number was lately, for music that nobody knows beforehand.
	std::vector<float> m_heard;
	double m_lastHeard = 0.0;
};
static Card s_card;

static ImGuiID getParameterID()
{
	return ImGui::GetID("##motion");
}

static bool isOnScreen()
{
	return s_card.m_ID != 0 && s_card.m_lastFrame >= ImGui::GetFrameCount() - 1;
}

static bool isOpen()
{
	return s_card.m_ID == getParameterID() && isOnScreen();
}

bool MotionCard::close()
{
	const bool l_wasOpen = isOnScreen();
	s_card = Card();
	return l_wasOpen;
}

void MotionCard::open(int p_index, bool p_isAxisChosen)
{
	if (!isOpen())
	{
		s_card = Card();
		s_card.m_ID = getParameterID();
	}
	s_card.m_index = p_index;
	s_card.m_isAxisChosen = p_isAxisChosen;
	s_card.m_lastFrame = ImGui::GetFrameCount();
}

int MotionCard::getFirstMoving(const Parameter& p_parameter)
{
	const std::vector<Number>& l_numbers = p_parameter.m_numbers;
	const auto l_first = std::find_if(l_numbers.begin(), l_numbers.end(), [](const Number& p_number) { return p_number.isMoving(); });
	return l_first == l_numbers.end() ? 0 : (int)(l_first - l_numbers.begin());
}

// WHAT IS SHOWN

static const char* getLabel(Choice p_choice)
{
	switch (p_choice)
	{
	case Choice::SWING: return "Swing";
	case Choice::SPIN: return "Spin";
	case Choice::FLOW: return "Flow";
	case Choice::CIRCLE: return "Circle";
	case Choice::RAINBOW: return "Rainbow";
	case Choice::BOUNCE: return "Bounce";
	case Choice::DRIFT: return "Drift";
	case Choice::MUSIC: return "Music";
	default: return "Pulse";
	}
}

static const char* getDescription(Choice p_choice)
{
	switch (p_choice)
	{
	case Choice::SWING: return "Back and forth";
	case Choice::SPIN: return "Round and round";
	case Choice::FLOW: return "One way, and then it starts over";
	case Choice::CIRCLE: return "Around in a circle";
	case Choice::RAINBOW: return "Through all the colors";
	case Choice::BOUNCE: return "Like a ball on the ground";
	case Choice::DRIFT: return "Wanders around";
	case Choice::MUSIC: return "Dances to a beat, a song or the microphone";
	default: return "A quick beat, and slowly back";
	}
}

static ImU32 getColorAt(const Parameter& p_parameter, float p_moment)
{
	float l_color[3];
	for (int i = 0; i < 3; i++)
	{
		l_color[i] = p_parameter.m_numbers[i].m_motion.getValue(p_moment);
	}
	return ColorPicker::toColor(l_color);
}

// A curve from one moment to another. It has gaps where the motion starts over.
static void drawCurve(ImDrawList* p_drawList, const ImRect& p_rect, const Motion& p_motion, float p_moments, bool p_isUpsideDown, ImU32 p_color, float p_thickness)
{
	const int l_steps = (int)p_rect.GetWidth();
	const auto l_place = [&](float p_part, float p_progress) {
		return ImVec2(ImLerp(p_rect.Min.x, p_rect.Max.x, p_part), ImLerp(p_rect.Max.y, p_rect.Min.y, p_isUpsideDown ? 1.0f - p_progress : p_progress));
	};
	float l_last = 0.0f;
	for (int i = 0; i <= l_steps; i++)
	{
		const float l_part = (float)i / l_steps;
		const float l_progress = p_motion.getProgress(l_part * p_moments);
		if (p_motion.m_kind == Motion::Kind::SPIN && i > 0 && l_progress < l_last)
		{
			p_drawList->PathLineTo(l_place(l_part, 1.0f));
			p_drawList->PathStroke(p_color, 0, p_thickness);
			p_drawList->PathLineTo(l_place(l_part, 0.0f));
		}
		else
		{
			p_drawList->PathLineTo(l_place(l_part, l_progress));
		}
		l_last = l_progress;
	}
	p_drawList->PathStroke(p_color, 0, p_thickness);
}

// THE WAVE

void MotionCard::paintWave(ImDrawList* p_drawList, const ImVec2& p_middle, const ImVec2& p_size, float p_travel, ImU32 p_color)
{
	const int l_steps = 24;
	for (int i = 0; i <= l_steps; i++)
	{
		const float l_part = (float)i / l_steps - 0.5f;
		p_drawList->PathLineTo(p_middle + ImVec2(p_size.x * l_part, 0.5f * p_size.y * std::sin(FULL_TURN * (1.25f * l_part - p_travel))));
	}
	p_drawList->PathStroke(ImGui::GetColorU32(p_color), 0, 2.2f);
}

void MotionCard::drawWave(Parameter& p_parameter, const Parameter* p_default, float p_height)
{
	ImGuiWindow* l_window = ImGui::GetCurrentWindow();
	if (l_window->SkipItems)
	{
		return;
	}
	const std::string l_name = "Move " + p_parameter.m_label;
	const ImGuiID l_ID = l_window->GetID(l_name.c_str());
	const ImRect l_rect(l_window->DC.CursorPos, l_window->DC.CursorPos + ImVec2(theme::ROW_SIZE, p_height));
	ImGui::ItemSize(l_rect.GetSize());
	if (!ImGui::ItemAdd(l_rect, l_ID))
	{
		return;
	}
	bool l_isHovered, l_isHeld;
	const bool l_isPressed = ImGui::ButtonBehavior(l_rect, l_ID, &l_isHovered, &l_isHeld);
	const bool l_isMoving = p_parameter.isMoving(), l_isOpen = isOpen();
	theme::tooltip(l_isOpen ? "" : l_isMoving ? "Change how it moves" : "Let it move");
	ItemFinder::add(l_name, l_rect.Min, l_rect.Max);

	const float l_hover = theme::animate(l_ID, l_isHovered ? 1.0f : 0.0f, 0.0f);
	const float l_active = theme::animate(ImHashStr("moving", 0, l_ID), l_isMoving ? 1.0f : 0.0f, l_isMoving ? 1.0f : 0.0f);
	const float l_open = theme::animate(ImHashStr("open", 0, l_ID), l_isOpen ? 1.0f : 0.0f, l_isOpen ? 1.0f : 0.0f);
	const float l_press = theme::spring(ImHashStr("press", 0, l_ID), l_isHeld ? 0.8f : 1.0f, 1.0f);
	ImDrawList* l_drawList = l_window->DrawList;
	const ImU32 l_background = theme::mix(theme::mix(theme::fade(theme::FIELD, std::max(l_hover, l_active)), theme::HOVER, l_hover), theme::YELLOW, l_open);
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(l_background), theme::FIELD_ROUNDING);
	// The wave travels with the time, so that it also shows when that stands still. Once a second or so is lively enough.
	const float l_travel = l_isMoving ? std::max(std::round(Timeline::getLength() * 0.8f), 1.0f) * Timeline::getMoment() : 0.0f;
	const float l_height = (8.0f + 3.0f * std::max(l_hover, l_active)) * std::min(p_height / theme::ROW_SIZE + 0.1f, 1.0f);
	const ImU32 l_color = theme::mix(theme::mix(theme::QUIET, theme::TEXT, l_hover), theme::YELLOW, l_active);
	paintWave(l_drawList, l_rect.GetCenter(), ImVec2(18.0f, l_height) * l_press, l_travel, theme::mix(l_color, theme::INK, l_open));

	if (!l_isPressed)
	{
		return;
	}
	if (isOpen())
	{
		close();
	}
	else if (l_isMoving)
	{
		open(getFirstMoving(p_parameter));
	}
	else
	{
		const bool l_isFirst = !Scene::getSingleton()->hasMotion();
		const Choice l_choice = MotionMaker::getFirstChoice(p_parameter);
		const int l_index = MotionMaker::getBestIndex(p_parameter, p_default, l_choice);
		MotionMaker::start(p_parameter, p_default, l_index, l_choice);
		const Number& l_number = p_parameter.m_numbers[l_index];
		if (l_isFirst && l_number.m_motion.m_from != l_number.m_motion.m_to)
		{
			// Nothing else moves yet, so it can start where it is.
			const float l_progress = (l_number.m_value - l_number.m_motion.m_from) / (l_number.m_motion.m_to - l_number.m_motion.m_from);
			Timeline::setMoment(l_number.m_motion.findMoment(l_progress, 0.0f));
		}
		Timeline::setPlaying(true);
		open(l_index);
	}
}

// PARTS OF THE CARD

// Returns false when someone closed it.
static bool drawTitle(const Parameter& p_parameter)
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	theme::drawText(ImGui::GetWindowDrawList(), l_corner + ImVec2(2.0f, 3.0f), theme::TEXT, p_parameter.m_label, theme::TEXT_SIZE, true);
	const float l_size = 26.0f;
	ImGui::SetCursorScreenPos(l_corner + ImVec2(WIDTH - l_size, 0.0f));
	const bool l_isClosed = theme::iconButton(ICON_X, "Close##Close motion", false, "", l_size);
	return !l_isClosed;
}

static void drawAxes(const Parameter& p_parameter)
{
	static const ImU32 s_colors[3] = { theme::RED, theme::GREEN, theme::BLUE };
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImVec2 l_size((WIDTH - 2.0f * GAP) / 3.0f, 30.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	for (int i = 0; i < 3; i++)
	{
		const std::string l_name = std::string("Axis ") + AXES[i];
		ImGui::SetCursorScreenPos(l_corner + ImVec2(i * (l_size.x + GAP), 0.0f));
		const ImRect l_rect(ImGui::GetCursorScreenPos(), ImGui::GetCursorScreenPos() + l_size);
		if (ImGui::InvisibleButton(l_name.c_str(), l_size))
		{
			s_card.m_index = i;
			s_card.m_isAxisChosen = true;
		}
		const float l_on = theme::animate(ImGui::GetItemID(), s_card.m_index == i ? 1.0f : ImGui::IsItemHovered() ? 0.5f : 0.0f, s_card.m_index == i ? 1.0f : 0.0f);
		l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::mix(theme::fade(theme::FIELD, 0.5f), theme::HOVER, l_on)), theme::FIELD_ROUNDING);
		theme::drawTextCentered(l_drawList, l_rect.GetCenter(), theme::mix(theme::fade(s_colors[i], 0.75f), s_colors[i], l_on), AXES[i], theme::TEXT_SIZE, true);
		if (p_parameter.m_numbers[i].isMoving())
		{
			l_drawList->AddCircleFilled(ImVec2(l_rect.Max.x - 12.0f, l_rect.GetCenter().y), 3.5f, ImGui::GetColorU32(theme::YELLOW));
		}
		ItemFinder::add(l_name, l_rect.Min, l_rect.Max);
	}
}

// The line of a choice that has a curve. The dot runs along it.
static ImVec2 drawCurvePicture(ImDrawList* p_drawList, const ImRect& p_rect, Choice p_choice, ImU32 p_color)
{
	Motion l_motion;
	float l_seconds = 3.0f, l_moments = 1.0f;
	switch (p_choice)
	{
	case Choice::FLOW:
		l_motion.m_kind = Motion::Kind::SPIN;
		l_motion.m_repeats = 2;
		break;
	case Choice::BOUNCE:
	case Choice::PULSE:
		l_motion.m_kind = p_choice == Choice::BOUNCE ? Motion::Kind::BOUNCE : Motion::Kind::PULSE;
		l_motion.m_repeats = 2;
		l_seconds = 2.4f;
		break;
	case Choice::DRIFT:
		// All of it would be too much for a picture this small.
		l_motion.m_kind = Motion::Kind::DRIFT;
		l_motion.m_offset = 0.3f;
		l_moments = 0.65f;
		break;
	default:
		l_motion.m_kind = Motion::Kind::SWING;
		break;
	}
	drawCurve(p_drawList, p_rect, l_motion, l_moments, false, ImGui::GetColorU32(p_color), 2.2f);
	const float l_part = std::fmod(s_card.m_clock / l_seconds, 1.0f);
	return ImVec2(ImLerp(p_rect.Min.x, p_rect.Max.x, l_part), ImLerp(p_rect.Max.y, p_rect.Min.y, l_motion.getProgress(l_part * l_moments)));
}

// The little picture of a choice, with a dot that moves like it.
static void drawPicture(ImDrawList* p_drawList, const ImRect& p_rect, Choice p_choice, ImU32 p_color, ImU32 p_dotColor)
{
	const float l_radius = p_rect.GetHeight() * 0.5f, l_angle = FULL_TURN * s_card.m_clock / 3.0f;
	const ImVec2 l_middle = p_rect.GetCenter(), l_direction(std::cos(l_angle), std::sin(l_angle));
	ImVec2 l_dot = l_middle + l_direction * l_radius;
	float l_dotRadius = 4.0f;
	if (p_choice == Choice::SPIN)
	{
		p_drawList->AddCircle(l_middle, l_radius, ImGui::GetColorU32(p_color), 0, 2.2f);
	}
	else if (p_choice == Choice::RAINBOW)
	{
		const int l_parts = 24;
		for (int i = 0; i < l_parts; i++)
		{
			p_drawList->PathArcTo(l_middle, l_radius, FULL_TURN * i / l_parts, FULL_TURN * (i + 1.3f) / l_parts, 3);
			p_drawList->PathStroke(ImGui::GetColorU32((ImU32)ImColor::HSV((float)i / l_parts, 0.65f, 1.0f)), 0, 3.5f);
		}
	}
	else if (p_choice == Choice::CIRCLE)
	{
		// Seen from the side, so the dot is bigger in front.
		const ImVec2 l_size(p_rect.GetWidth() * 0.48f, p_rect.GetHeight() * 0.3f);
		const int l_steps = 40;
		for (int i = 0; i < l_steps; i++)
		{
			p_drawList->PathLineTo(l_middle + ImVec2(std::cos(FULL_TURN * i / l_steps), std::sin(FULL_TURN * i / l_steps)) * l_size);
		}
		p_drawList->PathStroke(ImGui::GetColorU32(p_color), ImDrawFlags_Closed, 2.2f);
		l_dot = l_middle + l_direction * l_size;
		l_dotRadius += 1.2f * l_direction.y;
	}
	else
	{
		l_dot = drawCurvePicture(p_drawList, p_rect, p_choice, p_color);
	}
	p_drawList->AddCircleFilled(l_dot, l_dotRadius, ImGui::GetColorU32(p_dotColor));
}

// Music is for everything, so it has a line of its own below the others. Returns whether someone clicked on it.
static bool drawMusicChoice(bool p_isOn)
{
	const ImVec2 l_start = ImGui::GetCursorScreenPos(), l_size(WIDTH, theme::ROW_SIZE);
	const std::string l_label = getLabel(Choice::MUSIC);
	const bool l_isClicked = ImGui::InvisibleButton(l_label.c_str(), l_size);
	theme::tooltip(p_isOn ? "" : getDescription(Choice::MUSIC));
	const ImGuiID l_ID = ImGui::GetItemID();
	const float l_hover = theme::animate(l_ID, ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
	const float l_on = theme::animate(ImHashStr("on", 0, l_ID), p_isOn ? 1.0f : 0.0f, p_isOn ? 1.0f : 0.0f);
	const ImU32 l_color = theme::mix(theme::mix(theme::QUIET, theme::TEXT, l_hover), theme::INK, l_on);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_start, l_start + l_size, ImGui::GetColorU32(theme::mix(theme::mix(theme::FIELD, theme::HOVER, l_hover), theme::YELLOW, l_on)), 12.0f);
	const ImVec2 l_middle = l_start + l_size * 0.5f;
	theme::drawTextCentered(l_drawList, l_middle, l_color, ICON_MUSIC_NOTE "  " + l_label);
	// Bars like those of a music player on both sides.
	const int l_bars = 7;
	for (int i = 0; i < l_bars; i++)
	{
		Motion l_motion;
		l_motion.m_kind = Motion::Kind::DRIFT;
		l_motion.m_offset = 0.37f * i;
		const float l_height = 4.0f + 14.0f * l_motion.getProgress(s_card.m_clock / 4.0f);
		for (const float l_side : { -1.0f, 1.0f })
		{
			const ImVec2 l_bar(l_middle.x + l_side * (50.0f + 10.0f * i), l_middle.y);
			l_drawList->AddRectFilled(l_bar - ImVec2(2.5f, 0.5f * l_height), l_bar + ImVec2(2.5f, 0.5f * l_height), ImGui::GetColorU32(theme::mix(theme::YELLOW, theme::INK, l_on)), 2.5f);
		}
	}
	ItemFinder::add(l_label, l_start, l_start + l_size);
	return l_isClicked;
}

// Returns the one that someone clicked on, or NONE.
static Choice drawChoices(const Parameter& p_parameter, const Parameter* p_default)
{
	const Choice l_current = MotionMaker::getChoice(p_parameter, s_card.m_index);
	std::vector<Choice> l_choices = MotionMaker::getChoices(p_parameter, p_default);
	if (l_current != Choice::NONE && l_current != Choice::MUSIC && std::find(l_choices.begin(), l_choices.end(), l_current) == l_choices.end())
	{
		// Files can have others.
		l_choices.push_back(l_current);
	}
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImVec2 l_size((WIDTH - GAP * (l_choices.size() - 1)) / l_choices.size(), 64.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	Choice l_clicked = Choice::NONE;
	for (size_t i = 0; i < l_choices.size(); i++)
	{
		const std::string l_label = getLabel(l_choices[i]);
		const ImVec2 l_start = l_corner + ImVec2(i * (l_size.x + GAP), 0.0f);
		ImGui::SetCursorScreenPos(l_start);
		if (ImGui::InvisibleButton(l_label.c_str(), l_size))
		{
			l_clicked = l_choices[i];
		}
		const ImGuiID l_ID = ImGui::GetItemID();
		const bool l_isOn = l_choices[i] == l_current;
		theme::tooltip(l_isOn ? "" : getDescription(l_choices[i]));
		const float l_hover = theme::animate(l_ID, ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
		const float l_on = theme::animate(ImHashStr("on", 0, l_ID), l_isOn ? 1.0f : 0.0f, l_isOn ? 1.0f : 0.0f);
		const float l_grow = theme::spring(ImHashStr("grow", 0, l_ID), ImGui::IsItemActive() ? -2.0f : 0.0f, 0.0f);
		const ImRect l_rect(l_start - ImVec2(l_grow, l_grow), l_start + l_size + ImVec2(l_grow, l_grow));
		const ImU32 l_color = theme::mix(theme::mix(theme::QUIET, theme::TEXT, l_hover), theme::INK, l_on);
		l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::mix(theme::mix(theme::FIELD, theme::HOVER, l_hover), theme::YELLOW, l_on)), 12.0f);
		const float l_side = l_choices.size() > 4 ? 8.0f : 10.0f;
		drawPicture(l_drawList, ImRect(l_start + ImVec2(l_side, 11.0f), l_start + ImVec2(l_size.x - l_side, 35.0f)), l_choices[i], l_color, l_isOn ? theme::INK : theme::YELLOW);
		theme::pushFont(theme::Font::SMALL);
		const float l_textWidth = ImGui::CalcTextSize(l_label.c_str()).x;
		l_drawList->AddText(ImVec2(l_start.x + (l_size.x - l_textWidth) * 0.5f, l_start.y + 43.0f), ImGui::GetColorU32(l_color), l_label.c_str());
		theme::popFont();
		ItemFinder::add(l_label, l_rect.Min, l_rect.Max);
	}
	ImGui::SetCursorScreenPos(l_corner + ImVec2(0.0f, l_size.y + GAP));
	return drawMusicChoice(l_current == Choice::MUSIC) ? Choice::MUSIC : l_clicked;
}

// What comes from a file or the microphone, up to now.
static void drawHeard(ImDrawList* p_drawList, const ImRect& p_rect, float p_progress, bool p_isUpsideDown)
{
	const size_t l_count = 90;
	const double l_now = ImGui::GetTime();
	if (Timeline::isPlaying() && l_now - s_card.m_lastHeard > 0.03)
	{
		s_card.m_lastHeard = l_now;
		s_card.m_heard.push_back(p_progress);
		if (s_card.m_heard.size() > l_count)
		{
			s_card.m_heard.erase(s_card.m_heard.begin());
		}
	}
	const auto l_place = [&](float p_x, float p_level) { return ImVec2(p_x, ImLerp(p_rect.Max.y, p_rect.Min.y, p_isUpsideDown ? 1.0f - p_level : p_level)); };
	const float l_right = p_rect.Max.x - 14.0f, l_step = (l_right - p_rect.Min.x) / (l_count - 1);
	for (size_t i = 0; i < s_card.m_heard.size(); i++)
	{
		p_drawList->PathLineTo(l_place(l_right - l_step * (s_card.m_heard.size() - i), s_card.m_heard[i]));
	}
	const ImVec2 l_dot = l_place(l_right, p_progress);
	p_drawList->PathLineTo(l_dot);
	p_drawList->PathStroke(ImGui::GetColorU32(theme::fade(theme::YELLOW, 0.55f)), 0, 2.5f);
	p_drawList->AddCircleFilled(l_dot, 9.0f, ImGui::GetColorU32(theme::fade(theme::YELLOW, 0.25f)));
	p_drawList->AddCircleFilled(l_dot, 5.5f, ImGui::GetColorU32(theme::YELLOW));
}

// The colors of the whole loop next to each other, with round corners.
static void drawColors(ImDrawList* p_drawList, const ImRect& p_rect, const Parameter& p_parameter)
{
	const float l_rounding = theme::FIELD_ROUNDING, l_width = p_rect.GetWidth(), l_step = 0.5f;
	for (float l_x = 0.0f; l_x < l_width; l_x += l_step)
	{
		const float l_corner = std::max(l_rounding - std::min(l_x + 0.5f * l_step, l_width - l_x - 0.5f * l_step), 0.0f);
		const float l_inset = l_rounding - std::sqrt(std::max(l_rounding * l_rounding - l_corner * l_corner, 0.0f));
		p_drawList->AddRectFilled(ImVec2(p_rect.Min.x + l_x, p_rect.Min.y + l_inset), ImVec2(p_rect.Min.x + l_x + l_step, p_rect.Max.y - l_inset), ImGui::GetColorU32(getColorAt(p_parameter, l_x / l_width)));
	}
}

// The whole loop, with a dot where it is right now. Dragging it goes to another moment.
static void drawLoop(const Parameter& p_parameter, const Motion& p_motion)
{
	const bool l_isColor = p_parameter.m_type == Parameter::Type::COLOR;
	const bool l_isLive = p_motion.isMusic() && Music::isLive();
	const ImVec2 l_size(WIDTH, l_isColor && !l_isLive ? 34.0f : 70.0f);
	const ImRect l_rect(ImGui::GetCursorScreenPos(), ImGui::GetCursorScreenPos() + l_size);
	ImGui::InvisibleButton("Loop", l_size);
	ItemFinder::add("Loop", l_rect.Min, l_rect.Max);
	if (ImGui::IsItemActive() && !l_isLive)
	{
		Timeline::hold();
		if (ImGui::IsMousePosValid())
		{
			Timeline::setMoment(ImClamp((ImGui::GetIO().MousePos.x - l_rect.Min.x) / l_size.x, 0.0f, 0.999f));
		}
	}
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const float l_x = l_rect.Min.x + l_size.x * Timeline::getMoment();
	if (l_isColor && !l_isLive)
	{
		drawColors(l_drawList, l_rect, p_parameter);
		const float l_lineX = ImClamp(l_x, l_rect.Min.x + 5.0f, l_rect.Max.x - 5.0f);
		l_drawList->AddRectFilled(ImVec2(l_lineX - 3.0f, l_rect.Min.y - 3.0f), ImVec2(l_lineX + 3.0f, l_rect.Max.y + 3.0f), ImGui::GetColorU32(theme::PANEL), 3.0f);
		l_drawList->AddRectFilled(ImVec2(l_lineX - 1.5f, l_rect.Min.y - 2.0f), ImVec2(l_lineX + 1.5f, l_rect.Max.y + 2.0f), ImGui::GetColorU32(theme::TEXT), 1.5f);
		return;
	}
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::BACKGROUND), theme::FIELD_ROUNDING);
	const ImRect l_inside(l_rect.Min + ImVec2(0.0f, 13.0f), l_rect.Max - ImVec2(0.0f, 13.0f));
	const bool l_isUpsideDown = p_motion.m_from > p_motion.m_to;
	if (l_isLive)
	{
		l_drawList->PushClipRect(l_rect.Min, l_rect.Max, true);
		drawHeard(l_drawList, l_inside, p_motion.getProgress(), l_isUpsideDown);
		l_drawList->PopClipRect();
		return;
	}
	l_drawList->PushClipRect(l_rect.Min, l_rect.Max, true);
	drawCurve(l_drawList, l_inside, p_motion, 1.0f, l_isUpsideDown, ImGui::GetColorU32(theme::fade(theme::YELLOW, 0.55f)), 2.5f);
	l_drawList->PopClipRect();
	const float l_progress = p_motion.getProgress();
	const ImVec2 l_dot(l_x, ImLerp(l_inside.Max.y, l_inside.Min.y, l_isUpsideDown ? 1.0f - l_progress : l_progress));
	l_drawList->AddLine(ImVec2(l_x, l_rect.Min.y + 4.0f), ImVec2(l_x, l_rect.Max.y - 4.0f), ImGui::GetColorU32(theme::fade(theme::TEXT, 0.15f)), 1.5f);
	l_drawList->AddCircleFilled(l_dot, 9.0f, ImGui::GetColorU32(theme::fade(theme::YELLOW, 0.25f)));
	l_drawList->AddCircleFilled(l_dot, 5.5f, ImGui::GetColorU32(theme::YELLOW));
}

// One of three next to each other.
static bool drawOption(const char* p_label, bool p_isOn, float p_width)
{
	const ImRect l_rect(ImGui::GetCursorScreenPos(), ImGui::GetCursorScreenPos() + ImVec2(p_width, theme::ROW_SIZE));
	const bool l_isClicked = ImGui::InvisibleButton(p_label, l_rect.GetSize());
	const ImGuiID l_ID = ImGui::GetItemID();
	const float l_hover = theme::animate(l_ID, ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
	const float l_on = theme::animate(ImHashStr("on", 0, l_ID), p_isOn ? 1.0f : 0.0f, p_isOn ? 1.0f : 0.0f);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddRectFilled(l_rect.Min, l_rect.Max, ImGui::GetColorU32(theme::mix(theme::mix(theme::FIELD, theme::HOVER, l_hover), theme::YELLOW, l_on)), theme::FIELD_ROUNDING);
	theme::drawTextCentered(l_drawList, l_rect.GetCenter(), theme::mix(theme::mix(theme::QUIET, theme::TEXT, l_hover), theme::INK, l_on), p_label);
	ItemFinder::add(p_label, l_rect.Min, l_rect.Max);
	return l_isClicked;
}

// While someone changes one of the ends, everything stays at a moment where it is there, so that they see what they do.
static void holdEnd(const Motion& p_motion, int p_end)
{
	if (p_end >= 0 && p_end != s_card.m_heldEnd)
	{
		Timeline::setMoment(p_motion.findMoment((float)p_end, Timeline::getMoment()));
	}
	if (p_end >= 0)
	{
		if (p_motion.isMusic())
		{
			Music::setLevel((float)p_end);
		}
		Timeline::hold();
	}
	s_card.m_heldEnd = p_end;
}

static void drawEnds(Parameter& p_parameter)
{
	std::vector<Number>& l_numbers = p_parameter.m_numbers;
	const bool l_isColor = p_parameter.m_type == Parameter::Type::COLOR;
	const float l_buttonWidth = 26.0f, l_height = theme::ROW_SIZE;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	field::Options l_options;
	l_options.m_width = (WIDTH - l_buttonWidth - 2.0f * GAP) * 0.5f;
	int l_heldEnd = -1;
	for (const bool l_isTo : { false, true })
	{
		const std::string l_label = l_isTo ? "To" : "From";
		ImGui::SetCursorScreenPos(l_corner + ImVec2(l_isTo ? WIDTH - l_options.m_width : 0.0f, 0.0f));
		const auto l_getEnd = [&](int p_number) -> float& { return l_isTo ? l_numbers[p_number].m_motion.m_to : l_numbers[p_number].m_motion.m_from; };
		if (l_isColor)
		{
			float l_color[3] = { l_getEnd(0), l_getEnd(1), l_getEnd(2) };
			if (field::color(l_label, l_color, l_options) == field::Event::CHANGED)
			{
				for (int i = 0; i < 3; i++)
				{
					l_getEnd(i) = l_color[i];
				}
			}
		}
		else
		{
			field::number(l_label, l_getEnd(s_card.m_index), field::getFormat(p_parameter), l_options);
		}
		if (field::isInUse())
		{
			l_heldEnd = l_isTo ? 1 : 0;
		}
	}
	ImGui::SetCursorScreenPos(l_corner + ImVec2(l_options.m_width + GAP, (l_height - l_buttonWidth) * 0.5f));
	if (theme::iconButton(ICON_ARROWS_LEFT_RIGHT, "Swap##Swap ends", false, "", l_buttonWidth))
	{
		for (int i = 0; i < (int)l_numbers.size(); i++)
		{
			if (l_isColor || i == s_card.m_index)
			{
				std::swap(l_numbers[i].m_motion.m_from, l_numbers[i].m_motion.m_to);
			}
		}
	}
	holdEnd(l_numbers[s_card.m_index].m_motion, l_heldEnd);
	ImGui::SetCursorScreenPos(l_corner + ImVec2(0.0f, l_height + GAP));
}

// Which part of the music it follows, and where that comes from. The second one is the same for everything.
static void drawMusic(Parameter& p_parameter)
{
	const std::vector<int> l_group = MotionMaker::getGroup(p_parameter, s_card.m_index);
	const float l_third = (WIDTH - 2.0f * GAP) / 3.0f;
	const Motion::Kind l_kind = p_parameter.m_numbers[s_card.m_index].m_motion.m_kind;
	const std::pair<const char*, Motion::Kind> l_bands[] = { { "Bass", Motion::Kind::BASS }, { "Middle", Motion::Kind::MIDDLE }, { "Treble", Motion::Kind::TREBLE } };
	for (const auto& l_band : l_bands)
	{
		if (l_band.second != Motion::Kind::BASS)
		{
			ImGui::SameLine();
		}
		if (drawOption(l_band.first, l_kind == l_band.second, l_third))
		{
			for (const int l_member : l_group)
			{
				p_parameter.m_numbers[l_member].m_motion.m_kind = l_band.second;
			}
			s_card.m_heard.clear();
		}
	}
	if (!Music::canPlay())
	{
		ImGui::PushStyleColor(ImGuiCol_Text, theme::QUIET);
		ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + WIDTH);
		ImGui::TextUnformatted("It follows a demo beat, which only plays in the browser version.");
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
		return;
	}

	struct Option
	{
		const char* m_name;
		Music::Source m_source;
		const char* m_description;
	};
	static const Option s_options[] = {
		{ "Beat", Music::Source::BEAT, "A demo beat that fits into the loop" },
		{ "File", Music::Source::FILE, "Pick music from your computer. It stays there, and isn't part of the scene." },
		{ "Mic", Music::Source::MICROPHONE, "Listen to the room. Nothing gets recorded or sent anywhere." },
	};
	const float l_width = (WIDTH - theme::ROW_SIZE - 3.0f * GAP) / 3.0f;
	const Music::Source l_source = Music::getSource();
	for (const Option& l_option : s_options)
	{
		// Another click on the file asks for another one.
		if (drawOption(l_option.m_name, l_source == l_option.m_source, l_width) && (l_source != l_option.m_source || l_source == Music::Source::FILE))
		{
			Music::chooseSource(l_option.m_source);
			s_card.m_heard.clear();
		}
		theme::tooltip(l_option.m_description);
		ImGui::SameLine();
	}
	if (l_source == Music::Source::MICROPHONE)
	{
		ImGui::Dummy(ImVec2(theme::ROW_SIZE, theme::ROW_SIZE));
	}
	else if (theme::iconButton(ICON_SPEAKER_HIGH, Music::isAudible() ? "Turn off the sound" : "Turn on the sound", Music::isAudible()))
	{
		Music::setAudible(!Music::isAudible());
	}
}

static void drawTiming(Parameter& p_parameter)
{
	const std::vector<int> l_group = MotionMaker::getGroup(p_parameter, s_card.m_index);
	const Motion l_before = p_parameter.m_numbers[s_card.m_index].m_motion;
	field::Options l_options;
	l_options.m_width = WIDTH;

	field::Format l_repeatsFormat;
	l_repeatsFormat.m_speed = 0.1f;
	l_repeatsFormat.m_min = 1.0f;
	l_repeatsFormat.m_max = 32.0f;
	l_repeatsFormat.m_isWhole = true;
	float l_repeats = (float)l_before.m_repeats;
	l_options.m_description = "How often it does that in one loop.";
	field::number("Times per loop", l_repeats, l_repeatsFormat, l_options);

	field::Format l_offsetFormat;
	l_offsetFormat.m_speed = 0.5f;
	l_offsetFormat.m_max = 100.0f;
	l_offsetFormat.m_unit = "%";
	float l_offset = std::round(1000.0f * l_before.m_offset) / 10.0f;
	l_options.m_description = "Give things different head starts, and they move one after the other.";
	const bool l_isOffsetNew = field::number("Head start", l_offset, l_offsetFormat, l_options) == field::Event::CHANGED;

	for (const int l_member : l_group)
	{
		Motion& l_motion = p_parameter.m_numbers[l_member].m_motion;
		l_motion.m_repeats = (int)std::lround(l_repeats);
		if (l_isOffsetNew)
		{
			// The two axes of a circle keep their distance, for instance.
			const float l_new = l_motion.m_offset + l_offset / 100.0f - l_before.m_offset;
			l_motion.m_offset = l_new - std::floor(l_new);
		}
	}
}

// THE CARD

static void choose(Parameter& p_parameter, const Parameter* p_default, Choice p_choice)
{
	const Choice l_current = MotionMaker::getChoice(p_parameter, s_card.m_index);
	if (p_choice == l_current)
	{
		return;
	}
	if (l_current != Choice::NONE)
	{
		std::map<int, Motion>& l_before = s_card.m_before[{ s_card.m_index, l_current }];
		l_before.clear();
		for (const int l_member : MotionMaker::getGroup(p_parameter, s_card.m_index))
		{
			l_before[l_member] = p_parameter.m_numbers[l_member].m_motion;
		}
		MotionMaker::stop(p_parameter, s_card.m_index);
	}
	const int l_best = MotionMaker::getBestIndex(p_parameter, p_default, p_choice);
	if (!s_card.m_isAxisChosen && !p_parameter.m_numbers[l_best].isMoving())
	{
		s_card.m_index = l_best;
	}
	// Other axes can have started to do something else in the meantime.
	const std::map<int, Motion>& l_known = s_card.m_before[{ s_card.m_index, p_choice }];
	const auto l_isMoving = [&](const std::pair<const int, Motion>& p_member) { return p_parameter.m_numbers[p_member.first].isMoving(); };
	if (l_known.empty() || std::any_of(l_known.begin(), l_known.end(), l_isMoving))
	{
		MotionMaker::start(p_parameter, p_default, s_card.m_index, p_choice, s_card.m_isAxisChosen);
	}
	else
	{
		for (const auto& l_member : l_known)
		{
			p_parameter.m_numbers[l_member.first].m_motion = l_member.second;
		}
	}
	Timeline::setPlaying(true);
}

void MotionCard::draw(Parameter& p_parameter, const Parameter* p_default, const ImVec2& p_min, const ImVec2& p_max)
{
	if (!isOpen())
	{
		return;
	}
	s_card.m_lastFrame = ImGui::GetFrameCount();
	// When it goes from one parameter to another, both of them come here in the same frame.
	static int s_lastDrawn = -1;
	if (s_lastDrawn == ImGui::GetFrameCount())
	{
		return;
	}
	s_lastDrawn = ImGui::GetFrameCount();
	// It can have stopped because of an undo.
	if (!p_parameter.isMoving())
	{
		close();
		return;
	}
	if (Timeline::isPlaying())
	{
		s_card.m_clock += ImGui::GetIO().DeltaTime;
	}

	const ImVec2 l_padding(14.0f, 12.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, l_padding);
	const bool l_isVisible = theme::beginCard("Motion", p_min, p_max, WIDTH + 2.0f * l_padding.x, false);
	ImGui::PopStyleVar();
	if (!l_isVisible)
	{
		return;
	}
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(GAP, GAP));
	ImGui::PushOverrideID(s_card.m_ID);
	bool l_staysOpen = drawTitle(p_parameter);
	if (p_parameter.m_type == Parameter::Type::VECTOR)
	{
		drawAxes(p_parameter);
	}
	ImGui::PushID(s_card.m_index);
	const Choice l_clicked = drawChoices(p_parameter, p_default);
	if (l_clicked != Choice::NONE)
	{
		choose(p_parameter, p_default, l_clicked);
	}
	if (p_parameter.m_numbers[s_card.m_index].isMoving())
	{
		drawLoop(p_parameter, p_parameter.m_numbers[s_card.m_index].m_motion);
		if (MotionMaker::getChoice(p_parameter, s_card.m_index) != Choice::RAINBOW)
		{
			drawEnds(p_parameter);
		}
		if (p_parameter.m_numbers[s_card.m_index].m_motion.isMusic())
		{
			drawMusic(p_parameter);
		}
		else
		{
			drawTiming(p_parameter);
		}
		if (theme::button("Stop moving", theme::Look::NORMAL, WIDTH))
		{
			MotionMaker::stop(p_parameter, s_card.m_index);
			l_staysOpen &= p_parameter.isMoving();
		}
	}
	else
	{
		ImGui::PushStyleColor(ImGuiCol_Text, theme::QUIET);
		ImGui::TextUnformatted((std::string("Pick one to move it along ") + AXES[s_card.m_index] + " too.").c_str());
		ImGui::PopStyleColor();
	}
	ImGui::PopID();
	ImGui::PopID();
	ImGui::PopStyleVar();
	theme::endCard();
	if (!l_staysOpen)
	{
		close();
	}
}

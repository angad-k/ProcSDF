#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/PlayBar.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include "ImGUI/imgui_internal.h"
#include "Common/Timeline.h"
#include "GUI/Field.h"
#include "GUI/ItemFinder.h"
#include "GUI/MotionCard.h"
#include "GUI/Theme.h"
#include "GUI/VideoDialog.h"
#include "Scene/Scene.h"

static const float GAP = 10.0f;
static const float BUTTON_RADIUS = 17.0f;

// People also hold the space bar to move the canvas with the mouse, so only a short tap counts.
static bool isSpaceTapped()
{
	static bool s_isTap = false;
	static float s_heldTime = 0.0f;
	const ImGuiIO& l_io = ImGui::GetIO();
	// A tap must not look long only because a frame took long.
	s_heldTime += std::min(l_io.DeltaTime, 0.1f);
	if (ImGui::IsKeyPressed(ImGuiKey_Space, false))
	{
		s_heldTime = 0.0f;
		s_isTap = !l_io.WantTextInput && !l_io.KeyCtrl && !l_io.KeySuper && !l_io.KeyAlt && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
	}
	if (ImGui::IsAnyMouseDown() || (ImGui::IsKeyDown(ImGuiKey_Space) && s_heldTime > 0.4f))
	{
		s_isTap = false;
	}
	return ImGui::IsKeyReleased(ImGuiKey_Space) && s_isTap;
}

// For people who haven't found out yet how things start to move.
static void drawHint(const ImRect& p_rect)
{
	const std::string l_start = "Click", l_end = "next to a number and it moves";
	const float l_size = 17.0f, l_waveWidth = 34.0f;
	const float l_startWidth = theme::getTextSize(l_start, l_size).x;
	const ImVec2 l_middle = p_rect.GetCenter();
	const float l_x = l_middle.x - 0.5f * (l_startWidth + l_waveWidth + theme::getTextSize(l_end, l_size).x);
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	theme::drawText(l_drawList, ImVec2(l_x, l_middle.y - l_size * 0.5f), theme::QUIET, l_start, l_size);
	MotionCard::paintWave(l_drawList, ImVec2(l_x + l_startWidth + l_waveWidth * 0.5f, l_middle.y + 1.0f), ImVec2(18.0f, 10.0f), 0.0f, theme::YELLOW);
	theme::drawText(l_drawList, ImVec2(l_x + l_startWidth + l_waveWidth, l_middle.y - l_size * 0.5f), theme::QUIET, l_end, l_size);
}

// A triangle with round corners that points to the right.
static void drawTriangle(ImDrawList* p_drawList, const ImVec2& p_middle, float p_size, ImU32 p_color)
{
	const float l_radius = p_size * 0.22f, l_third = IM_PI / 3.0f;
	p_drawList->PathArcTo(p_middle + ImVec2(-0.5f, -0.866f) * p_size, l_radius, 3.0f * l_third, 5.0f * l_third);
	p_drawList->PathArcTo(p_middle + ImVec2(p_size, 0.0f), l_radius, -l_third, l_third);
	p_drawList->PathArcTo(p_middle + ImVec2(-0.5f, 0.866f) * p_size, l_radius, l_third, 3.0f * l_third);
	p_drawList->PathFillConvex(ImGui::GetColorU32(p_color));
}

static void drawButton(const ImVec2& p_middle)
{
	const std::string l_name = Timeline::isPlaying() ? "Pause" : "Play";
	const ImVec2 l_radius(BUTTON_RADIUS, BUTTON_RADIUS);
	ImGui::SetCursorScreenPos(p_middle - l_radius);
	const bool l_isClicked = ImGui::InvisibleButton("Play or pause", l_radius * 2.0f);
	theme::tooltip(l_name + "  (Space)");
	ItemFinder::add(l_name, p_middle - l_radius, p_middle + l_radius);
	const float l_hover = theme::animate(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);
	// It pops up when the first thing starts to move.
	const float l_scale = theme::spring(ImGui::GetID("scale"), ImGui::IsItemActive() ? 0.88f : ImGui::IsItemHovered() ? 1.06f : 1.0f, 0.3f);
	if (l_isClicked || isSpaceTapped())
	{
		Timeline::setPlaying(!Timeline::isPlaying());
	}

	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_drawList->AddCircleFilled(p_middle, BUTTON_RADIUS * l_scale, ImGui::GetColorU32(theme::mix(theme::YELLOW, theme::TEXT, 0.25f * l_hover)));
	if (Timeline::isPlaying())
	{
		for (const float l_side : { -1.0f, 1.0f })
		{
			const ImVec2 l_bar = p_middle + ImVec2(4.0f * l_side, 0.0f) * l_scale, l_half = ImVec2(2.0f, 6.5f) * l_scale;
			l_drawList->AddRectFilled(l_bar - l_half, l_bar + l_half, ImGui::GetColorU32(theme::INK), 1.5f);
		}
	}
	else
	{
		drawTriangle(l_drawList, p_middle + ImVec2(1.5f, 0.0f), 6.5f * l_scale, theme::INK);
	}
}

// The loop from start to end, with a dot for every second. People can go to any moment with it.
static void drawMoments(const ImRect& p_rect)
{
	const float l_radius = 8.0f, l_start = p_rect.Min.x + l_radius, l_width = std::max(p_rect.GetWidth() - 2.0f * l_radius, 1.0f), l_middle = p_rect.GetCenter().y;
	ImGui::SetCursorScreenPos(p_rect.Min);
	ImGui::InvisibleButton("Moment", p_rect.GetSize());
	ItemFinder::add("Moment", p_rect.Min, p_rect.Max);
	const bool l_isHeld = ImGui::IsItemActive();
	if (l_isHeld)
	{
		Timeline::hold();
		if (ImGui::IsMousePosValid())
		{
			// The end of the loop is also its start, and the dot shouldn't jump there.
			Timeline::setMoment(ImClamp((ImGui::GetIO().MousePos.x - l_start) / l_width, 0.0f, 0.9999f));
		}
	}
	if (l_isHeld || ImGui::IsItemHovered())
	{
		ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
	}
	const float l_hover = theme::animate(ImGui::GetItemID(), l_isHeld || ImGui::IsItemHovered() ? 1.0f : 0.0f, 0.0f);

	const float l_x = l_start + l_width * Timeline::getMoment();
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	const auto l_line = [&](float p_from, float p_to, ImU32 p_color) {
		l_drawList->AddRectFilled(ImVec2(p_from, l_middle - 4.0f), ImVec2(p_to, l_middle + 4.0f), ImGui::GetColorU32(p_color), 4.0f);
	};
	l_line(l_start - 4.0f, l_start + l_width + 4.0f, theme::FIELD);
	l_line(l_start - 4.0f, l_x, theme::YELLOW);
	const float l_length = Timeline::getLength();
	for (const float l_step : { 1.0f, 5.0f, 10.0f })
	{
		if (l_width * l_step / l_length < 14.0f && l_step < 10.0f)
		{
			continue;
		}
		for (float l_second = l_step; l_second < l_length - 0.01f; l_second += l_step)
		{
			const float l_dot = l_start + l_width * l_second / l_length;
			l_drawList->AddCircleFilled(ImVec2(l_dot, l_middle), 1.5f, ImGui::GetColorU32(l_dot < l_x ? theme::fade(theme::INK, 0.4f) : theme::fade(theme::QUIET, 0.6f)));
		}
		break;
	}
	l_drawList->AddCircleFilled(ImVec2(l_x, l_middle), l_radius + 2.0f * l_hover, ImGui::GetColorU32(theme::YELLOW));
	l_drawList->AddCircleFilled(ImVec2(l_x, l_middle), 3.5f + 1.5f * l_hover, ImGui::GetColorU32(theme::TEXT));
}

static std::string toSeconds(float p_seconds)
{
	char l_text[16];
	snprintf(l_text, sizeof(l_text), "%.1f", p_seconds);
	return l_text;
}

void PlayBar::draw()
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const ImRect l_rect(l_corner, l_corner + ImVec2(ImGui::GetContentRegionAvail().x, HEIGHT));
	if (!Scene::getSingleton()->hasMotion())
	{
		drawHint(l_rect);
		return;
	}
	const float l_middle = l_rect.GetCenter().y, l_top = l_middle - theme::ROW_SIZE * 0.5f;
	drawButton(ImVec2(l_rect.Min.x + BUTTON_RADIUS + 2.0f, l_middle));

	// From the right: the button for videos, the length of the loop and the time.
	float l_right = l_rect.Max.x;
	if (VideoDialog::isAvailable() && l_rect.GetWidth() >= 360.0f)
	{
		l_right -= theme::ROW_SIZE;
		ImGui::SetCursorScreenPos(ImVec2(l_right, l_top));
		if (theme::iconButton(ICON_FILM_STRIP, "Save as video"))
		{
			VideoDialog::open();
		}
		l_right -= 4.0f;
	}
	field::Format l_format;
	l_format.m_speed = 0.05f;
	l_format.m_min = Timeline::MINIMUM_LENGTH;
	l_format.m_max = Timeline::MAXIMUM_LENGTH;
	l_format.m_unit = " s";
	l_format.m_canSlide = false;
	field::Options l_options;
	l_options.m_width = 64.0f;
	l_options.m_description = "How long one loop takes.";
	l_right -= l_options.m_width;
	ImGui::SetCursorScreenPos(ImVec2(l_right, l_top));
	float l_length = Timeline::getLength();
	if (field::number("##Loop length", l_length, l_format, l_options) == field::Event::CHANGED)
	{
		Timeline::setLength(l_length);
	}

	// All digits have the same width, so the time only needs as much room as the end of the loop.
	const std::string l_of = "of";
	const float l_ofWidth = theme::getTextSize(l_of).x, l_timeWidth = theme::getTextSize(toSeconds(Timeline::getLength()), theme::TEXT_SIZE, true).x;
	ImDrawList* l_drawList = ImGui::GetWindowDrawList();
	l_right -= l_ofWidth + 6.0f;
	theme::drawText(l_drawList, ImVec2(l_right, l_middle - theme::TEXT_SIZE * 0.5f), theme::QUIET, l_of);
	const std::string l_time = toSeconds(std::floor(Timeline::getMoment() * Timeline::getLength() * 10.0f + 0.001f) / 10.0f);
	l_right -= 5.0f;
	theme::drawText(l_drawList, ImVec2(l_right - theme::getTextSize(l_time, theme::TEXT_SIZE, true).x, l_middle - theme::TEXT_SIZE * 0.5f), theme::TEXT, l_time, theme::TEXT_SIZE, true);
	l_right -= l_timeWidth;

	const float l_left = l_rect.Min.x + 2.0f * BUTTON_RADIUS + 2.0f + GAP;
	drawMoments(ImRect(l_left, l_top, std::max(l_right - GAP, l_left + 20.0f), l_top + theme::ROW_SIZE));
}

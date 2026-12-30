#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/NodePainter.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "ImGUI/imgui_internal.h"
#include "GUI/Theme.h"
#include "Scene/Scene.h"

static const float PIN_DISTANCE = 22.0f;
static const float PIN_RADIUS = 6.5f;
static const float ICON_RADIUS = 19.0f;
static const float ICON_MIDDLE = 28.0f;
static const float TEXT_START = 55.0f;
static const float SUMMARY_SIZE = 16.0f;
// Smaller text can't be read, so nodes show less when they are small, but always something.
static const float SMALLEST_NAME = 15.0f;
static const float SMALLEST_SUMMARY = 13.5f;
static const float ZOOM_FOR_EVERYTHING = 0.7f;
static const float ZOOM_FOR_ICONS = 0.6f;
static const float ZOOM_FOR_NAMES = 0.34f;

ImVec2 NodePainter::getSize(const Node& p_node)
{
	return ImVec2(NODE_WIDTH, NODE_HEIGHT + PIN_DISTANCE * std::max((int)p_node.m_inputs.size() - 2, 0));
}

ImVec2 NodePainter::getInputPin(const Node& p_node, int p_input)
{
	return ImVec2(0.0f, getSize(p_node).y * 0.5f + (p_input - ((int)p_node.m_inputs.size() - 1) * 0.5f) * PIN_DISTANCE);
}

ImVec2 NodePainter::getOutputPin(const Node& p_node)
{
	return ImVec2(NODE_WIDTH, getSize(p_node).y * 0.5f);
}

static std::string formatNumber(float p_value)
{
	char l_text[32];
	snprintf(l_text, sizeof(l_text), std::fabs(p_value) >= 100.0f ? "%.0f" : "%.2f", p_value);
	std::string l_number = l_text;
	if (l_number.find('.') != std::string::npos)
	{
		l_number.erase(l_number.find_last_not_of('0') + 1);
		if (l_number.back() == '.')
		{
			l_number.pop_back();
		}
	}
	return l_number == "-0" ? "0" : l_number;
}

static std::string summarize(const Parameter& p_parameter)
{
	for (const Number& l_number : p_parameter.m_numbers)
	{
		if (l_number.isMoving())
		{
			const char* const l_verbs[] = { "", " swings", " spins", " bounces", " drifts", " pulses", " dances", " dances", " dances" };
			const size_t l_kind = (size_t)l_number.m_motion.m_kind;
			return p_parameter.m_label + (l_kind < IM_ARRAYSIZE(l_verbs) ? l_verbs[l_kind] : " moves");
		}
	}
	const std::vector<Number>& l_numbers = p_parameter.m_numbers;
	std::string l_text = p_parameter.m_label + " ";
	switch (p_parameter.m_type)
	{
	case Parameter::Type::SWITCH:
		return l_text + (l_numbers[0].m_value > 0.5f ? "on" : "off");
	case Parameter::Type::ANGLE:
		return l_text + formatNumber(l_numbers[0].m_value) + "\xc2\xb0";
	default:
		break;
	}
	const bool l_isUniform = std::all_of(l_numbers.begin(), l_numbers.end(), [&](const Number& p_number) { return p_number.m_value == l_numbers[0].m_value; });
	for (size_t i = 0; i < (l_isUniform ? 1 : l_numbers.size()); i++)
	{
		l_text += (i > 0 ? ", " : "") + formatNumber(l_numbers[i].m_value);
	}
	return l_text;
}

std::string NodePainter::summarize(const Node& p_node)
{
	if (p_node.is(NodeKind::OBJECT))
	{
		return Scene::getSingleton()->getMaterial(p_node.m_materialID)->m_name;
	}
	if (p_node.m_type->m_hasText)
	{
		return p_node.m_text;
	}
	// What someone changed says more than what is always like this.
	std::string l_summary;
	const std::vector<Parameter>& l_defaults = p_node.m_type->m_parameters;
	for (size_t i = 0; i < p_node.m_parameters.size(); i++)
	{
		if (!p_node.m_parameters[i].hasSameValue(l_defaults[i]))
		{
			l_summary += (l_summary.empty() ? "" : ", ") + ::summarize(p_node.m_parameters[i]);
		}
	}
	return l_summary.empty() && !p_node.m_parameters.empty() ? ::summarize(p_node.m_parameters[0]) : l_summary;
}

static void drawBadge(ImDrawList* p_drawList, const ImVec2& p_middle, float p_zoom, ImU32 p_color, const char* p_icon)
{
	p_drawList->AddCircleFilled(p_middle, 12.5f * p_zoom, ImGui::GetColorU32(theme::CANVAS));
	p_drawList->AddCircleFilled(p_middle, 10.5f * p_zoom, ImGui::GetColorU32(p_color));
	theme::drawTextCentered(p_drawList, p_middle, theme::INK, p_icon, 15.0f * p_zoom);
}

void NodePainter::drawNode(ImDrawList* p_drawList, const Node& p_node, const ImVec2& p_corner, float p_zoom, const Look& p_look)
{
	const ImVec2 l_size = getSize(p_node) * p_zoom;
	const ImVec2 l_end = p_corner + l_size;
	const ImU32 l_color = theme::getColor(*p_node.m_type);
	const float l_rounding = theme::NODE_ROUNDING * p_zoom;
	const bool l_isObject = p_node.is(NodeKind::OBJECT), l_isMap = p_zoom < ZOOM_FOR_NAMES, l_hasIcon = p_zoom >= ZOOM_FOR_ICONS;
	const bool l_isBeside = l_hasIcon || l_isObject;
	const std::string& l_label = p_node.m_type->m_label;
	const float l_nameSize = std::max(theme::TEXT_SIZE * p_zoom, SMALLEST_NAME);
	const float l_left = p_corner.x + (l_isBeside ? TEXT_START * p_zoom : 3.0f), l_textWidth = l_end.x - l_left - (l_isBeside ? 9.0f * p_zoom : 3.0f);
	// An icon says more than a part of a name.
	const bool l_hasName = l_hasIcon || (!l_isMap && theme::getTextSize(l_label, l_nameSize, true).x <= l_textWidth);
	const auto l_dim = [&](ImU32 p_color) {
		return ImGui::GetColorU32(theme::mix(theme::CANVAS, p_color, p_look.m_presence));
	};

	if (l_hasIcon)
	{
		// A few layers look like a soft shadow, and they are a lot cheaper than one.
		for (float l_grow = 6.0f; l_grow > 0.0f; l_grow -= 2.0f)
		{
			const ImVec2 l_layer = ImVec2(l_grow, l_grow) * p_zoom, l_down(0.0f, (3.0f + 2.0f * p_look.m_hover) * p_zoom);
			p_drawList->AddRectFilled(p_corner - l_layer + l_down, l_end + l_layer + l_down, ImGui::GetColorU32(IM_COL32(5, 3, 12, 44)), l_rounding + l_layer.x);
		}
	}
	if (p_look.m_selection > 0.0f)
	{
		const ImVec2 l_ring = ImVec2(2.0f, 2.0f) * p_look.m_selection, l_glow = ImVec2(7.0f, 7.0f) * p_look.m_selection;
		p_drawList->AddRectFilled(p_corner - l_glow, l_end + l_glow, ImGui::GetColorU32(theme::fade(theme::PINK, 0.16f * p_look.m_selection)), l_rounding + l_glow.x);
		p_drawList->AddRectFilled(p_corner - l_ring, l_end + l_ring, ImGui::GetColorU32(theme::fade(theme::PINK, p_look.m_selection)), l_rounding + l_ring.x);
	}

	const float l_strength = (l_hasIcon ? 0.14f : l_isMap ? 0.8f : 0.42f) + 0.09f * p_look.m_hover;
	p_drawList->AddRectFilled(p_corner, l_end, l_dim(theme::mix(theme::PANEL, l_color, l_strength)), l_rounding);
	const ImVec2 l_iconMiddle = p_corner + ImVec2(l_hasName ? ICON_MIDDLE * p_zoom : l_size.x * 0.5f, l_size.y * 0.5f);
	if (l_isObject)
	{
		theme::drawBall(p_drawList, l_iconMiddle, ICON_RADIUS * p_zoom, *Scene::getSingleton()->getMaterial(p_node.m_materialID));
	}
	else if (l_hasIcon)
	{
		p_drawList->AddCircleFilled(l_iconMiddle, ICON_RADIUS * p_zoom, l_dim(l_color));
		theme::drawTextCentered(p_drawList, l_iconMiddle, l_dim(theme::INK), theme::getIcon(*p_node.m_type), 25.0f * p_zoom);
	}
	else if (!l_hasName)
	{
		theme::drawTextCentered(p_drawList, l_iconMiddle, l_dim(l_isMap ? theme::INK : theme::TEXT), theme::getIcon(*p_node.m_type), 46.0f * p_zoom);
	}
	if (l_isMap)
	{
		return;
	}
	if (p_look.m_selection < 1.0f)
	{
		p_drawList->AddRect(p_corner + ImVec2(0.5f, 0.5f), l_end - ImVec2(0.5f, 0.5f), l_dim(theme::mix(theme::PANEL, l_color, l_strength + 0.24f)), l_rounding, 0, 1.0f);
	}

	const std::string l_summary = p_zoom >= ZOOM_FOR_EVERYTHING ? summarize(p_node) : "";
	const float l_summarySize = std::max(SUMMARY_SIZE * p_zoom, SMALLEST_SUMMARY);
	const float l_top = p_corner.y + (l_size.y - l_nameSize - (l_summary.empty() ? 0.0f : l_summarySize)) * 0.5f;
	if (l_hasName)
	{
		const std::string l_name = theme::shorten(l_label, l_textWidth, l_nameSize, true);
		const float l_indent = l_isBeside ? 0.0f : (l_textWidth - theme::getTextSize(l_name, l_nameSize, true).x) * 0.5f;
		theme::drawText(p_drawList, ImVec2(l_left + l_indent, l_top), l_dim(theme::TEXT), l_name, l_nameSize, true);
	}
	if (!l_summary.empty())
	{
		theme::drawText(p_drawList, ImVec2(l_left, l_top + l_nameSize), l_dim(theme::QUIET), theme::shorten(l_summary, l_textWidth, l_summarySize), l_summarySize);
	}

	ImVec2 l_badge(l_end.x - 14.0f * p_zoom, p_corner.y + 1.0f * p_zoom);
	if (std::any_of(p_node.m_parameters.begin(), p_node.m_parameters.end(), [](const Parameter& p_parameter) { return p_parameter.isMoving(); }))
	{
		drawBadge(p_drawList, l_badge, p_zoom, theme::YELLOW, ICON_WAVE_SINE);
		l_badge.x -= 24.0f * p_zoom;
	}
	if (p_look.m_isIncomplete)
	{
		drawBadge(p_drawList, l_badge, p_zoom, theme::ORANGE, ICON_WARNING);
	}
}

void NodePainter::drawPin(ImDrawList* p_drawList, const ImVec2& p_middle, float p_zoom, ImU32 p_nodeColor, ImU32 p_wireColor, float p_glow, float p_presence)
{
	const auto l_dim = [&](ImU32 p_color) {
		return ImGui::GetColorU32(theme::mix(theme::CANVAS, p_color, p_presence));
	};
	const float l_radius = std::max(PIN_RADIUS * p_zoom, 2.5f) * (1.0f + 0.45f * p_glow);
	if (p_glow > 0.0f)
	{
		p_drawList->AddCircleFilled(p_middle, l_radius + 6.0f * p_zoom * p_glow, ImGui::GetColorU32(theme::fade(p_nodeColor, 0.3f * p_glow)));
	}
	p_drawList->AddCircleFilled(p_middle, l_radius + 2.5f * p_zoom, ImGui::GetColorU32(theme::CANVAS));
	if (p_wireColor != 0)
	{
		p_drawList->AddCircleFilled(p_middle, l_radius, l_dim(p_wireColor));
	}
	else
	{
		p_drawList->AddCircleFilled(p_middle, l_radius, l_dim(theme::mix(theme::QUIET, p_nodeColor, p_glow)));
		p_drawList->AddCircleFilled(p_middle, l_radius - 2.5f * p_zoom, l_dim(theme::mix(theme::FIELD, p_nodeColor, p_glow)));
	}
}

NodePainter::Curve::Curve(const ImVec2& p_start, const ImVec2& p_end, float p_zoom, float p_swing)
{
	const float l_x = p_end.x - p_start.x, l_y = std::fabs(p_end.y - p_start.y);
	// Wires that go back to the left need a wider bow.
	const float l_reach = l_x > 0.0f ? std::max(l_x * 0.5f, std::min(l_y * 0.4f, 60.0f * p_zoom))
		: std::min(40.0f * p_zoom - l_x * 0.5f, 160.0f * p_zoom) + std::min(l_y * 0.15f, 40.0f * p_zoom);
	m_points[0] = p_start;
	m_points[1] = p_start + ImVec2(l_reach, p_swing);
	m_points[2] = p_end + ImVec2(-l_reach, p_swing);
	m_points[3] = p_end;
}

float NodePainter::Curve::getDistance(const ImVec2& p_position) const
{
	const ImVec2 l_closest = ImBezierCubicClosestPoint(m_points[0], m_points[1], m_points[2], m_points[3], p_position, 24);
	return std::sqrt(ImLengthSqr(l_closest - p_position));
}

bool NodePainter::Curve::overlaps(const ImVec2& p_min, const ImVec2& p_max) const
{
	ImRect l_box(m_points[0], m_points[0]);
	for (const ImVec2& l_point : m_points)
	{
		l_box.Add(l_point);
	}
	return l_box.Overlaps(ImRect(p_min, p_max));
}

void NodePainter::drawWire(ImDrawList* p_drawList, const Curve& p_curve, ImU32 p_color, float p_zoom, float p_glow)
{
	const ImVec2* l_points = p_curve.m_points;
	const float l_width = std::max(3.5f * p_zoom, 1.5f) + 1.5f * p_glow * p_zoom;
	const auto l_draw = [&](ImU32 p_layerColor, float p_width) {
		p_drawList->AddBezierCubic(l_points[0], l_points[1], l_points[2], l_points[3], ImGui::GetColorU32(p_layerColor), p_width);
	};
	if (p_glow > 0.0f)
	{
		l_draw(theme::fade(p_color, 0.25f * p_glow), l_width + 12.0f * p_zoom);
	}
	if (p_zoom > ZOOM_FOR_NAMES)
	{
		// Makes it easier to follow wires that cross.
		l_draw(theme::CANVAS, l_width + 3.0f * p_zoom);
	}
	l_draw(p_color, l_width);
}

void NodePainter::drawGrid(ImDrawList* p_drawList, const ImVec2& p_min, const ImVec2& p_max, const ImVec2& p_offset, float p_zoom)
{
	// Zooming out leaves out every second dot, so that there are never too many.
	float l_step = 28.0f * p_zoom;
	while (l_step < 20.0f)
	{
		l_step *= 2.0f;
	}
	const float l_radius = 1.1f;
	const ImU32 l_color = ImGui::GetColorU32(theme::fade(theme::QUIET, 0.17f));
	const float l_left = p_min.x + ImFmod(ImFmod(p_offset.x - p_min.x, l_step) + l_step, l_step);
	const float l_top = p_min.y + ImFmod(ImFmod(p_offset.y - p_min.y, l_step) + l_step, l_step);
	const ImDrawListFlags l_flags = p_drawList->Flags;
	p_drawList->Flags &= ~ImDrawListFlags_AntiAliasedFill;
	for (float l_y = l_top; l_y < p_max.y; l_y += l_step)
	{
		for (float l_x = l_left; l_x < p_max.x; l_x += l_step)
		{
			p_drawList->AddRectFilled(ImVec2(l_x - l_radius, l_y - l_radius), ImVec2(l_x + l_radius, l_y + l_radius), l_color);
		}
	}
	p_drawList->Flags = l_flags;
}

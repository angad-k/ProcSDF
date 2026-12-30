#include "GUI/ParameterEditor.h"
#include <algorithm>
#include <cmath>
#include "ImGUI/imgui.h"
#include "Common/MotionMaker.h"
#include "Common/Timeline.h"
#include "GUI/Field.h"
#include "GUI/MotionCard.h"
#include "GUI/Theme.h"

static const float ROW_GAP = 6.0f;
static const float LABEL_HEIGHT = 24.0f;
static const char* const AXES[3] = { "x", "y", "z" };
static const ImU32 AXIS_COLORS[3] = { theme::RED, theme::GREEN, theme::BLUE };

static const Parameter* findDefault(const std::vector<Parameter>& p_defaults, const std::string& p_key)
{
	const auto l_default = std::find_if(p_defaults.begin(), p_defaults.end(), [&](const Parameter& p_default) { return p_default.m_key == p_key; });
	return l_default == p_defaults.end() ? nullptr : &*l_default;
}

// What the arrow of a row brings back, or nothing when there is no need for an arrow.
static std::string getOriginal(const Parameter& p_parameter, const Parameter* p_default)
{
	if (!p_default || p_parameter.isMoving() || p_parameter.hasSameValue(*p_default))
	{
		return "";
	}
	if (p_parameter.m_type == Parameter::Type::COLOR)
	{
		return "the usual color";
	}
	std::string l_text;
	for (const Number& l_number : p_default->m_numbers)
	{
		l_text += (l_text.empty() ? "" : ", ") + field::toText(l_number.m_value, field::getFormat(p_parameter));
	}
	return l_text;
}

// The three numbers of a vector, below its label.
static void drawAxes(Parameter& p_parameter)
{
	const field::Format l_format = field::getFormat(p_parameter);
	field::Options l_options;
	l_options.m_width = (ImGui::GetContentRegionAvail().x - 2.0f * ROW_GAP) / 3.0f;
	for (int i = 0; i < 3; i++)
	{
		if (i > 0)
		{
			ImGui::SameLine();
		}
		l_options.m_labelColor = AXIS_COLORS[i];
		if (field::number(std::string(AXES[i]) + "##" + p_parameter.m_label + " " + AXES[i], p_parameter.m_numbers[i], l_format, l_options) == field::Event::CLICKED)
		{
			MotionCard::open(i, true);
		}
	}
}

static field::Event drawColor(Parameter& p_parameter, const field::Options& p_options)
{
	std::vector<Number>& l_numbers = p_parameter.m_numbers;
	float l_color[3] = { l_numbers[0].get(), l_numbers[1].get(), l_numbers[2].get() };
	field::Options l_options = p_options;
	l_options.m_isMoving = p_parameter.isMoving();
	// A rainbow has no ends, so it shows how far around it is.
	const float l_turns = Timeline::getMoment() * l_numbers[0].m_motion.m_repeats + l_numbers[0].m_motion.m_offset;
	l_options.m_progress = MotionMaker::getChoice(p_parameter, 0) == MotionMaker::Choice::RAINBOW ? l_turns - std::floor(l_turns) : l_numbers[0].m_motion.getProgress(Timeline::getMoment());
	const field::Event l_event = field::color(p_parameter.m_label, l_color, l_options);
	if (l_event == field::Event::CHANGED)
	{
		for (int i = 0; i < 3; i++)
		{
			l_numbers[i].m_value = l_color[i];
		}
	}
	return l_event;
}

// A switch has only two states, so there is no need for an arrow that goes back.
static void drawSwitch(Parameter& p_parameter)
{
	float& l_value = p_parameter.m_numbers[0].m_value;
	bool l_isOn = l_value > 0.5f;
	field::Options l_options;
	l_options.m_width = ImGui::GetContentRegionAvail().x - 46.0f - ROW_GAP;
	l_options.m_description = p_parameter.m_description;
	const bool l_isLabelClicked = field::label(p_parameter.m_label + "##Label of " + p_parameter.m_label, theme::ROW_SIZE, l_options) == field::Event::CLICKED;
	ImGui::SameLine();
	if (theme::toggle("##" + p_parameter.m_label, l_isOn) || l_isLabelClicked)
	{
		l_value = l_value > 0.5f ? 0.0f : 1.0f;
	}
}

static void drawRow(Parameter& p_parameter, const Parameter* p_default, bool p_canMove)
{
	const ImVec2 l_corner = ImGui::GetCursorScreenPos();
	const float l_width = ImGui::GetContentRegionAvail().x;
	const bool l_isVector = p_parameter.m_type == Parameter::Type::VECTOR;
	// What a file has made move can always be stopped.
	const bool l_hasWave = (p_canMove && MotionMaker::canMove(p_parameter)) || p_parameter.isMoving();
	field::Options l_options;
	l_options.m_width = l_hasWave ? l_width - theme::ROW_SIZE - ROW_GAP : l_width;
	l_options.m_description = p_parameter.m_description;
	l_options.m_original = getOriginal(p_parameter, p_default);
	field::Event l_event = field::Event::NONE;
	if (p_parameter.m_type == Parameter::Type::SWITCH && !l_hasWave)
	{
		drawSwitch(p_parameter);
	}
	else if (p_parameter.m_type == Parameter::Type::COLOR)
	{
		l_event = drawColor(p_parameter, l_options);
	}
	else if (l_isVector)
	{
		l_event = field::label(p_parameter.m_label, LABEL_HEIGHT, l_options);
	}
	else
	{
		l_event = field::number(p_parameter.m_label, p_parameter.m_numbers[0], field::getFormat(p_parameter), l_options);
	}
	if (l_event == field::Event::RESET)
	{
		p_parameter.m_numbers = p_default->m_numbers;
	}
	else if (l_event == field::Event::CLICKED && p_parameter.isMoving())
	{
		MotionCard::open(MotionCard::getFirstMoving(p_parameter));
	}
	if (l_hasWave)
	{
		ImGui::SameLine();
		MotionCard::drawWave(p_parameter, p_default, l_isVector ? LABEL_HEIGHT : theme::ROW_SIZE);
	}
	if (l_isVector)
	{
		drawAxes(p_parameter);
	}
	MotionCard::draw(p_parameter, p_default, l_corner, ImVec2(l_corner.x + l_width, ImGui::GetCursorScreenPos().y - ROW_GAP));
}

void ParameterEditor::draw(std::vector<Parameter>& p_parameters, const std::vector<Parameter>& p_defaults, bool p_canMove)
{
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ROW_GAP, ROW_GAP));
	for (Parameter& l_parameter : p_parameters)
	{
		ImGui::PushID(l_parameter.m_key.c_str());
		drawRow(l_parameter, findDefault(p_defaults, l_parameter.m_key), p_canMove);
		ImGui::PopID();
	}
	ImGui::PopStyleVar();
}

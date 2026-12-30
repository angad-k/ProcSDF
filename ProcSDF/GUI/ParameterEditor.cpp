#include "GUI/ParameterEditor.h"
#include <algorithm>
#include "ImGUI/imgui.h"
#include "GUI/Field.h"
#include "GUI/Theme.h"

static const float ROW_GAP = 6.0f;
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

static field::Event drawVector(Parameter& p_parameter, const field::Options& p_options)
{
	const field::Event l_event = field::label(p_parameter.m_label, 22.0f, p_options);
	const field::Format l_format = field::getFormat(p_parameter);
	const float l_width = (ImGui::GetContentRegionAvail().x - 2.0f * ROW_GAP) / 3.0f;
	for (int i = 0; i < 3; i++)
	{
		if (i > 0)
		{
			ImGui::SameLine();
		}
		field::Options l_options;
		l_options.m_width = l_width;
		l_options.m_labelColor = AXIS_COLORS[i];
		field::number(std::string(AXES[i]) + "##" + p_parameter.m_label + " " + AXES[i], p_parameter.m_numbers[i].m_value, l_format, l_options);
	}
	return l_event;
}

static field::Event drawColor(Parameter& p_parameter, const field::Options& p_options)
{
	std::vector<Number>& l_numbers = p_parameter.m_numbers;
	float l_color[3] = { l_numbers[0].m_value, l_numbers[1].m_value, l_numbers[2].m_value };
	const field::Event l_event = field::color(p_parameter.m_label, l_color, p_options);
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

static void drawRow(Parameter& p_parameter, const Parameter* p_default)
{
	field::Options l_options;
	l_options.m_description = p_parameter.m_description;
	l_options.m_original = getOriginal(p_parameter, p_default);
	field::Event l_event = field::Event::NONE;
	switch (p_parameter.m_type)
	{
	case Parameter::Type::SWITCH:
		drawSwitch(p_parameter);
		break;
	case Parameter::Type::COLOR:
		l_event = drawColor(p_parameter, l_options);
		break;
	case Parameter::Type::VECTOR:
		l_event = drawVector(p_parameter, l_options);
		break;
	default:
		l_event = field::number(p_parameter.m_label, p_parameter.m_numbers[0].m_value, field::getFormat(p_parameter), l_options);
		break;
	}
	if (l_event == field::Event::RESET)
	{
		p_parameter.m_numbers = p_default->m_numbers;
	}
}

void ParameterEditor::draw(std::vector<Parameter>& p_parameters, const std::vector<Parameter>& p_defaults)
{
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ROW_GAP, ROW_GAP));
	for (Parameter& l_parameter : p_parameters)
	{
		ImGui::PushID(l_parameter.m_key.c_str());
		drawRow(l_parameter, findDefault(p_defaults, l_parameter.m_key));
		ImGui::PopID();
	}
	ImGui::PopStyleVar();
}

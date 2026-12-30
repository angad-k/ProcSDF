#include "GUI/ParameterEditor.h"
#include "ImGUI/imgui.h"

static void drawRow(Parameter& p_parameter)
{
	std::vector<Number>& l_numbers = p_parameter.m_numbers;
	switch (p_parameter.m_type)
	{
	case Parameter::Type::SWITCH:
	{
		bool l_isOn = l_numbers[0].m_value > 0.5f;
		if (ImGui::Checkbox("##value", &l_isOn))
		{
			l_numbers[0].m_value = l_isOn ? 1.0f : 0.0f;
		}
		break;
	}
	case Parameter::Type::COLOR:
	{
		float l_color[3] = { l_numbers[0].m_value, l_numbers[1].m_value, l_numbers[2].m_value };
		if (ImGui::ColorEdit3("##value", l_color))
		{
			for (int i = 0; i < 3; i++)
			{
				l_numbers[i].m_value = l_color[i];
			}
		}
		break;
	}
	case Parameter::Type::VECTOR:
	{
		float l_vector[3] = { l_numbers[0].m_value, l_numbers[1].m_value, l_numbers[2].m_value };
		if (ImGui::DragFloat3("##value", l_vector, p_parameter.m_speed, p_parameter.m_min, p_parameter.m_max))
		{
			for (int i = 0; i < 3; i++)
			{
				l_numbers[i].m_value = l_vector[i];
			}
		}
		break;
	}
	default:
		ImGui::DragFloat("##value", &l_numbers[0].m_value, p_parameter.m_speed, p_parameter.m_min, p_parameter.m_max,
			p_parameter.m_type == Parameter::Type::WHOLE ? "%.0f" : "%.3f", ImGuiSliderFlags_AlwaysClamp);
		break;
	}
}

void ParameterEditor::draw(std::vector<Parameter>& p_parameters, const std::vector<Parameter>&)
{
	for (Parameter& l_parameter : p_parameters)
	{
		ImGui::PushID(l_parameter.m_key.c_str());
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(l_parameter.m_label.c_str());
		if (!l_parameter.m_description.empty() && ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("%s", l_parameter.m_description.c_str());
		}
		ImGui::SameLine(110.0f);
		ImGui::SetNextItemWidth(-1.0f);
		drawRow(l_parameter);
		ImGui::PopID();
	}
}

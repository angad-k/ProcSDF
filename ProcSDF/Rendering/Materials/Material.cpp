#include "Rendering/Materials/Material.h"
#include <cstdio>
#include "GUI/GUI.h"
#include "GUI/GuiUtilities.h"
#include "Rendering/ShaderGenerator.h"

void Material::addFloat(const std::string& p_label, float p_default, float p_min, float p_max)
{
	m_floats.push_back({ p_label, p_default, 0.01f, p_min, p_max });
}

void Material::addFloat3(const std::string& p_label)
{
	m_float3s.push_back({ p_label });
}

std::string Material::getUniformName(const std::string& p_label) const
{
	return ShaderGenerator::toIdentifier("u_Material_" + std::to_string(m_ID) + "_" + p_label);
}

std::vector<Uniform> Material::getUniforms() const
{
	std::vector<Uniform> l_uniforms = { Uniform(getColorName(), m_color) };
	for (const Float3Parameter& l_float3 : m_float3s)
	{
		l_uniforms.push_back(Uniform(getUniformName(l_float3.m_label), l_float3.m_value));
	}
	for (const FloatParameter& l_float : m_floats)
	{
		l_uniforms.push_back(Uniform(getUniformName(l_float.m_label), l_float.m_value));
	}
	return l_uniforms;
}

std::string Material::getArguments(bool p_includeColor) const
{
	std::string l_arguments;
	const std::vector<Uniform> l_uniforms = getUniforms();
	for (size_t i = p_includeColor ? 0 : 1; i < l_uniforms.size(); i++)
	{
		l_arguments += (l_arguments.empty() ? "" : ", ") + l_uniforms[i].m_name;
	}
	return l_arguments;
}

bool Material::draw(bool p_canDelete)
{
	bool l_shouldDelete = false;
	if (m_isBeingEdited)
	{
		char l_name[256];
		snprintf(l_name, sizeof(l_name), "%s", m_name.c_str());
		if (ImGui::InputText("Name", l_name, sizeof(l_name)))
		{
			m_name = l_name;
		}
		ImGui::ColorEdit3("Material color", m_color);

		for (Float3Parameter& l_float3 : m_float3s)
		{
			ImGui::PushID(&l_float3);
			ImGui::DragFloat3(l_float3.m_label.c_str(), l_float3.m_value, 0.01f);
			ImGui::PopID();
		}
		for (FloatParameter& l_float : m_floats)
		{
			ImGui::PushID(&l_float);
			ImGui::DragFloat(l_float.m_label.c_str(), &l_float.m_value, l_float.m_speed, l_float.m_min, l_float.m_max);
			ImGui::PopID();
		}

		ImGui::BeginDisabled(!p_canDelete);
		l_shouldDelete = ImGui::Button("Delete Material");
		ImGui::EndDisabled();

		if (ImGui::Button("Done"))
		{
			m_isBeingEdited = false;
		}
	}
	else
	{
		const bool l_needsBlackText = !GUI_Utilities::isWhiteContrasting(m_color);
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(m_color[0], m_color[1], m_color[2], 1.0f));
		GUI::getSingleton()->pushMediumFont();
		if (l_needsBlackText)
		{
			ImGui::PushStyleColor(ImGuiCol_Text, imgui_colors::BLACK);
		}
		// Two materials can have the same name, and a name can be empty.
		if (ImGui::Button((m_name + "###edit").c_str()))
		{
			m_isBeingEdited = true;
		}
		if (l_needsBlackText)
		{
			ImGui::PopStyleColor();
		}
		ImGui::PopFont();
		ImGui::PopStyleColor();
	}
	return l_shouldDelete;
}

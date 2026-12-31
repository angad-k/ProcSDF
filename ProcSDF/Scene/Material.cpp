#include "Scene/Material.h"
#include "Common/custom.h"
#include "Rendering/ShaderGenerator.h"

static std::vector<MaterialTypePointer> makeMaterialTypes()
{
	std::vector<MaterialTypePointer> l_types;
	const auto l_add = [&](const std::string& p_name, const std::string& p_label, MaterialKind p_kind, const std::string& p_description, const std::vector<Parameter>& p_parameters) {
		l_types.push_back(std::make_shared<MaterialType>(MaterialType{ p_name, p_label, p_kind, p_description, p_parameters }));
	};
	const Parameter l_roughness = Parameter::number("roughness", "Roughness", 0.0f, 0.0f, 1.0f, 0.005f)
		.describe("0 is polished. Higher values blur what you see in it.");

	l_add("Diffuse", "Matte", MaterialKind::MATTE, "Like chalk or paper.", {
		Parameter::color("color", "Color", 1.0f, 0.0f, 0.0f),
	});
	l_add("Shiny", "Shiny", MaterialKind::SHINY, "Like candy, glazed clay or a car: a color under a clear coat.", {
		Parameter::color("color", "Color", 0.95f, 0.25f, 0.2f),
		l_roughness,
	});
	l_add("Metal", "Metal", MaterialKind::METAL, "Like a mirror with a tint.", {
		Parameter::color("color", "Color", 0.9f, 0.9f, 0.9f),
		l_roughness,
	});
	l_add("Dielectric", "Glass", MaterialKind::GLASS, "Lets light through and bends it.", {
		Parameter::color("color", "Color", 0.9f, 0.95f, 1.0f),
		Parameter::number("ior", "Bending", 1.5f, 0.1f, 3.0f, 0.005f).describe("How much it bends light. Water is 1.33, glass 1.5 and diamond 2.4. Below 1 it is like a bubble in water."),
		l_roughness,
	});
	l_add("Light", "Light", MaterialKind::LIGHT, "Glows and lights up what is around it.", {
		Parameter::color("color", "Color", 1.0f, 0.9f, 0.7f),
		Parameter::number("energy", "Strength", 1.0f, 0.0f, 100.0f, 0.05f),
	});
	l_add("Glow", "Glow", MaterialKind::GLOW, "Shines without lighting up what is around it. A scene can have thousands of these.", {
		Parameter::color("color", "Color", 0.3f, 0.9f, 1.0f),
		Parameter::number("energy", "Strength", 1.0f, 0.0f, 100.0f, 0.05f),
	});
	l_add("Windows", "Windows", MaterialKind::WINDOWS, "A wall full of windows. There is light behind some of them.", {
		Parameter::color("color", "Wall", 0.45f, 0.45f, 0.48f),
		Parameter::number("roughness", "Roughness", 0.8f, 0.0f, 1.0f, 0.005f).describe("How rough the wall is. 0 is polished."),
		Parameter::color("light", "Light", 1.0f, 0.75f, 0.42f),
		Parameter::number("energy", "Strength", 1.0f, 0.0f, 100.0f, 0.05f),
		Parameter::number("lit", "Lit", 0.35f, 0.0f, 1.0f, 0.005f).describe("How many windows have light, by chance."),
		Parameter::number("width", "Width", 0.5f, 0.01f, 1000.0f).describe("How far the windows are apart, from one to the next."),
		Parameter::number("height", "Floor height", 0.5f, 0.01f, 1000.0f).describe("How far the floors are apart."),
		Parameter::number("frame", "Wall between", 0.4f, 0.0f, 1.0f, 0.005f).describe("How much of the wall is in between the windows."),
		Parameter::number("shift", "Shift", 0.0f).describe("Lets some lights go on and others off. From 0 to 1 everything is as before, so it can spin."),
		Parameter::whole("seed", "Seed", 1, 0, 1000).describe("Another number lights up other windows."),
	});
	return l_types;
}

const std::vector<MaterialTypePointer>& getMaterialTypes()
{
	static const std::vector<MaterialTypePointer> s_types = makeMaterialTypes();
	return s_types;
}

MaterialTypePointer findMaterialType(const std::string& p_name)
{
	for (const MaterialTypePointer& l_type : getMaterialTypes())
	{
		if (l_type->m_name == p_name)
		{
			return l_type;
		}
	}
	return nullptr;
}

MaterialTypePointer makeCustomMaterialType(const std::string& p_code)
{
	const custom::Description l_description = custom::describe(p_code, true);
	const bool l_isPattern = l_description.m_kind == custom::Kind::PATTERN;
	if (!l_isPattern && l_description.m_kind != custom::Kind::SCATTER)
	{
		return nullptr;
	}
	MaterialType l_type;
	l_type.m_name = l_description.m_name;
	l_type.m_label = l_description.m_name;
	l_type.m_kind = l_isPattern ? MaterialKind::PATTERN : MaterialKind::CUSTOM;
	l_type.m_description = "Made with your own code.";
	l_type.m_parameters = l_description.m_parameters;
	l_type.m_argumentTypes = l_description.m_types;
	if (l_isPattern)
	{
		l_type.m_parameters.push_back(Parameter::toggle("surface_shine", "Shiny", true));
		l_type.m_parameters.push_back(Parameter::number("surface_roughness", "Roughness", 0.0f, 0.0f, 1.0f, 0.005f)
			.describe("0 is polished. Higher values blur what you see in it."));
	}
	return std::make_shared<MaterialType>(l_type);
}

Parameter& Material::getColor()
{
	for (Parameter& l_parameter : m_parameters)
	{
		if (l_parameter.m_type == Parameter::Type::COLOR)
		{
			return l_parameter;
		}
	}
	static Parameter s_white = Parameter::color("color", "Color", 1.0f, 1.0f, 1.0f);
	s_white.m_numbers = { Number(1.0f), Number(1.0f), Number(1.0f) };
	return s_white;
}

void Material::changeType(const MaterialTypePointer& p_type)
{
	m_parameters = takeOverValues(p_type->m_parameters, m_parameters, m_type->m_parameters);
	m_type = p_type;
}

std::string Material::getUniformName(const Parameter& p_parameter) const
{
	return ShaderGenerator::toIdentifier("u_Material_" + std::to_string(m_ID) + "_" + p_parameter.m_key);
}

std::vector<Uniform> Material::getUniforms() const
{
	std::vector<Uniform> l_uniforms;
	for (const Parameter& l_parameter : m_parameters)
	{
		l_uniforms.push_back(l_parameter.getUniform(getUniformName(l_parameter)));
	}
	return l_uniforms;
}

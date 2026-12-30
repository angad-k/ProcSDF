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
	const custom::Header l_header = custom::parseHeader(p_code);
	if (!l_header.isValidMaterial())
	{
		return nullptr;
	}
	MaterialType l_type;
	l_type.m_name = l_header.name;
	l_type.m_label = l_header.name;
	l_type.m_kind = MaterialKind::CUSTOM;
	l_type.m_description = "Made with your own GLSL code.";
	l_type.m_parameters.push_back(Parameter::color("color", "Color", 1.0f, 0.0f, 0.0f));
	for (const std::string& l_label : l_header.vec3Params)
	{
		l_type.m_parameters.push_back(Parameter::vector(l_label, l_label, 0.0f, 0.0f, 0.0f));
	}
	for (const std::string& l_label : l_header.floatParams)
	{
		l_type.m_parameters.push_back(Parameter::number(l_label, l_label, 0.0f));
	}
	return std::make_shared<MaterialType>(l_type);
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

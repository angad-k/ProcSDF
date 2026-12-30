#pragma once
#include <memory>
#include <string>
#include <vector>
#include "Common/parameter.h"

// What a surface does with light.
enum class MaterialKind
{
	MATTE,
	SHINY,
	METAL,
	GLASS,
	LIGHT,
	CUSTOM
};

// All there is to know about a sort of material.
struct MaterialType
{
	// In files, so it has to stay the same. For custom ones this is also the start of the name of their function.
	std::string m_name;
	// What people read.
	std::string m_label;
	MaterialKind m_kind = MaterialKind::MATTE;
	std::string m_description;
	// The first one is always the color.
	std::vector<Parameter> m_parameters;
};

typedef std::shared_ptr<const MaterialType> MaterialTypePointer;

// The ones that come with the app, in the order of the menus.
const std::vector<MaterialTypePointer>& getMaterialTypes();
// nullptr when the app doesn't come with one that has this name.
MaterialTypePointer findMaterialType(const std::string& p_name);
// Reads the comments at the top of a GLSL file. nullptr when they don't describe a material.
MaterialTypePointer makeCustomMaterialType(const std::string& p_code);

struct Material
{
	int m_ID = -1;
	std::string m_name;
	const MaterialTypePointer m_type;
	std::vector<Parameter> m_parameters;

	explicit Material(const MaterialTypePointer& p_type) : m_type(p_type), m_parameters(p_type->m_parameters) {}

	bool is(MaterialKind p_kind) const
	{
		return m_type->m_kind == p_kind;
	}
	Parameter& getColor()
	{
		return m_parameters[0];
	}
	const Parameter& getColor() const
	{
		return m_parameters[0];
	}
	std::string getUniformName(const Parameter& p_parameter) const;
	// Everything about it that the shader needs to know, as it is right now.
	std::vector<Uniform> getUniforms() const;
};

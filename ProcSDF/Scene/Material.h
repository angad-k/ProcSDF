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
	PATTERN, // matte or shiny, with a color for every place that someone's own code gives it
	CUSTOM, // someone's own code says where light goes
	WINDOWS, // a wall with windows, and light behind some of them
	GLOW // shines, but isn't a lamp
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
	// The first one is always the color, but a pattern might not have any.
	std::vector<Parameter> m_parameters;
	// What the code of a pattern or a custom material wants its parameters to be.
	std::vector<std::string> m_argumentTypes;
	bool isCode() const
	{
		return m_kind == MaterialKind::PATTERN || m_kind == MaterialKind::CUSTOM;
	}
};

typedef std::shared_ptr<const MaterialType> MaterialTypePointer;

// The ones that come with the app, in the order of the menus.
const std::vector<MaterialTypePointer>& getMaterialTypes();
// nullptr when the app doesn't come with one that has this name.
MaterialTypePointer findMaterialType(const std::string& p_name);
// Finds out what someone's own code is for. nullptr when it doesn't make a material.
MaterialTypePointer makeCustomMaterialType(const std::string& p_code);

struct Material
{
	int m_ID = -1;
	std::string m_name;
	MaterialTypePointer m_type;
	std::vector<Parameter> m_parameters;

	explicit Material(const MaterialTypePointer& p_type) : m_type(p_type), m_parameters(p_type->m_parameters) {}

	bool is(MaterialKind p_kind) const
	{
		return m_type->m_kind == p_kind;
	}
	// Its first color. For patterns without one that is white, and changing it makes no difference.
	Parameter& getColor();
	const Parameter& getColor() const
	{
		return const_cast<Material*>(this)->getColor();
	}
	// Uses other code. What people have set stays the same.
	void changeType(const MaterialTypePointer& p_type);
	std::string getUniformName(const Parameter& p_parameter) const;
	// Everything about it that the shader needs to know, as it is right now.
	std::vector<Uniform> getUniforms() const;
};

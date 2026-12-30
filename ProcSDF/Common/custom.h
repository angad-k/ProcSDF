#pragma once
#include <string>
#include <vector>
#include "Common/parameter.h"

// Finds out what custom GLSL code is for.
namespace custom
{
	enum class Kind
	{
		NONE,
		SHAPE, // float Name(vec3 position, ...): how far it is to the surface
		OPERATION, // float Name(float first, float second, ...): one distance out of others
		TRANSFORM, // vec3 Name(vec3 position, ...): where to look instead
		PATTERN, // vec3 Name(vec3 position, ...): the color there
		SCATTER // scatter_info Name_scatter(...): where light goes
	};

	struct Description
	{
		Kind m_kind = Kind::NONE;
		// The function that gets called. For a material it is without the _scatter at the end.
		std::string m_name;
		// Whether it is a shape that gets a vec2, like the ones for a heart or a star. It can have any depth then.
		bool m_isFlat = false;
		// What goes in before the parameters.
		std::vector<std::string> m_inputs;
		// They start with what someone wrote behind them, as in float size = 2.0, or with something that can be seen.
		std::vector<Parameter> m_parameters;
		// The GLSL types of what the function gets for them. A vec2 has two parameters, one for each of its numbers.
		// Code from before ProcSDF could read functions has always got vectors as three numbers, which is a split here.
		std::vector<std::string> m_types;
		// What is wrong with it, if the kind is NONE.
		std::string m_problem;
	};

	// Reads the last function in the code. Code from before ProcSDF could do that describes itself with comments:
	//   // type primitive
	//   // name Octahedron
	//   // float_params s
	// A function that gets a position and returns a vec3 is a pattern for a material, and otherwise a transform.
	Description describe(const std::string& p_code, bool p_isMaterial);

	// The code as the shader needs it. Different code often has helpers with the same names, so everything that it
	// defines gets another name there: the one that getUniqueName gives it. The line says where the compiler should
	// start counting, for instance #line 1 2.
	std::string prepare(const std::string& p_code, const std::string& p_name, bool p_isMaterial, const std::string& p_line);
	std::string getUniqueName(const std::string& p_function, const std::string& p_name, bool p_isMaterial);
	// Brings back the original names in what a compiler says.
	std::string withOriginalNames(const std::string& p_message, const std::string& p_name, bool p_isMaterial);
	// Says it in words that people who are new to GLSL understand, if it is one of the usual mistakes.
	std::string explain(const std::string& p_message);

	// What goes into a function after its first arguments: a uniform for each parameter, as the type that it has there.
	std::string getArguments(const std::vector<std::string>& p_types, const std::vector<std::string>& p_uniforms);
}

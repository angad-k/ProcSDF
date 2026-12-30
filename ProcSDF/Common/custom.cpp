#include "Common/custom.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <set>
#include <sstream>
#include <utility>

using custom::Description;
using custom::Kind;

// READING FUNCTIONS

struct Argument
{
	std::string m_type;
	std::string m_name;
	// What comes after the =, and where that starts and ends in the code. Empty when there is nothing.
	std::string m_value;
	size_t m_start = 0;
	size_t m_end = 0;
};

struct Function
{
	std::string m_type;
	std::string m_name;
	std::vector<Argument> m_arguments;
};

// All that some code defines for everyone.
struct Contents
{
	// The ones that have a body.
	std::vector<Function> m_functions;
	// Those of functions, variables and structs.
	std::set<std::string> m_names;
	std::set<std::string> m_macros;
};

static bool isPartOfName(char p_character)
{
	return std::isalnum((unsigned char)p_character) || p_character == '_';
}

// Puts spaces in place of comments, so that everything stays where it is.
static std::string withoutComments(const std::string& p_code)
{
	std::string l_code = p_code;
	const auto l_clear = [&](size_t p_from, size_t p_to) {
		for (size_t i = p_from; i < std::min(p_to, l_code.size()); i++)
		{
			l_code[i] = l_code[i] == '\n' ? '\n' : ' ';
		}
	};
	for (size_t i = 0; i + 1 < l_code.size(); i++)
	{
		if (l_code.compare(i, 2, "//") == 0)
		{
			l_clear(i, std::min(l_code.find('\n', i), l_code.size()));
		}
		else if (l_code.compare(i, 2, "/*") == 0)
		{
			const size_t l_end = l_code.find("*/", i + 2);
			l_clear(i, l_end == std::string::npos ? l_code.size() : l_end + 2);
		}
	}
	return l_code;
}

// The part of the code from p_from to p_to, which has something like: in float size = 2.0
static Argument readArgument(const std::string& p_code, size_t p_from, size_t p_to)
{
	Argument l_argument;
	const size_t l_equals = std::min(p_code.find('=', p_from), p_to);
	std::istringstream l_words(p_code.substr(p_from, l_equals - p_from));
	std::string l_word;
	while (l_words >> l_word)
	{
		if (l_word == "in" || l_word == "const" || l_word == "highp" || l_word == "mediump" || l_word == "lowp")
		{
			continue;
		}
		(l_argument.m_type.empty() ? l_argument.m_type : l_argument.m_name) = l_word;
	}
	if (l_equals < p_to)
	{
		l_argument.m_start = l_equals;
		l_argument.m_end = p_to;
		l_argument.m_value = p_code.substr(l_equals + 1, p_to - l_equals - 1);
	}
	return l_argument;
}

// The code may not have comments.
static Contents readContents(const std::string& p_code)
{
	Contents l_contents;
	int l_depth = 0;
	std::string l_last, l_beforeLast;
	for (size_t i = 0; i < p_code.size(); i++)
	{
		const char l_character = p_code[i];
		if (l_character == '#' && l_depth == 0)
		{
			size_t l_end = std::min(p_code.find('\n', i), p_code.size());
			while (l_end < p_code.size() && p_code[l_end - 1] == '\\')
			{
				l_end = std::min(p_code.find('\n', l_end + 1), p_code.size());
			}
			std::istringstream l_words(p_code.substr(i + 1, l_end - i - 1));
			std::string l_word, l_name;
			if (l_words >> l_word >> l_name && l_word == "define")
			{
				l_contents.m_macros.insert(l_name.substr(0, l_name.find('(')));
			}
			i = l_end;
			continue;
		}
		if (l_character == '{' || l_character == '}')
		{
			if (l_depth == 0 && l_beforeLast == "struct")
			{
				l_contents.m_names.insert(l_last);
			}
			l_depth += l_character == '{' ? 1 : -1;
			l_beforeLast.clear();
			l_last.clear();
			continue;
		}
		if (l_depth != 0 || std::isspace((unsigned char)l_character))
		{
			continue;
		}
		if (isPartOfName(l_character))
		{
			size_t l_end = i;
			while (l_end < p_code.size() && isPartOfName(p_code[l_end]))
			{
				l_end++;
			}
			l_beforeLast = l_last;
			l_last = p_code.substr(i, l_end - i);
			i = l_end - 1;
			continue;
		}
		if (l_character != '(')
		{
			const bool l_isPrecision = l_beforeLast == "highp" || l_beforeLast == "mediump" || l_beforeLast == "lowp";
			if (!l_last.empty() && !l_beforeLast.empty() && !l_isPrecision && (l_character == '=' || l_character == ';' || l_character == ',' || l_character == '['))
			{
				l_contents.m_names.insert(l_last);
			}
			int l_brackets = 0;
			while (l_character != ';' && i + 1 < p_code.size() && p_code[i + 1] != ';' && (l_brackets > 0 || p_code[i] != ','))
			{
				// What a variable starts with doesn't matter.
				l_brackets += p_code[i] == '(' || p_code[i] == '[' ? 1 : p_code[i] == ')' || p_code[i] == ']' ? -1 : 0;
				i++;
			}
			// More variables of the same type can come after a comma.
			l_beforeLast = p_code[i] == ',' ? l_beforeLast : "";
			l_last = l_beforeLast;
			continue;
		}
		if (l_last.empty() || l_beforeLast.empty())
		{
			l_last.clear();
			continue;
		}

		l_contents.m_names.insert(l_last);
		Function l_function{ l_beforeLast, l_last, {} };
		int l_open = 1;
		size_t l_start = ++i;
		for (; i < p_code.size() && l_open > 0; i++)
		{
			l_open += p_code[i] == '(' ? 1 : p_code[i] == ')' ? -1 : 0;
			if (l_open == 0 || (l_open == 1 && p_code[i] == ','))
			{
				const Argument l_argument = readArgument(p_code, l_start, i);
				if (!l_argument.m_type.empty() && l_argument.m_type != "void")
				{
					l_function.m_arguments.push_back(l_argument);
				}
				l_start = i + 1;
			}
		}
		const size_t l_next = p_code.find_first_not_of(" \t\r\n", i);
		if (l_next != std::string::npos && p_code[l_next] == '{')
		{
			l_contents.m_functions.push_back(l_function);
		}
		l_beforeLast.clear();
		l_last.clear();
		i--;
	}
	return l_contents;
}

// UNDERSTANDING THEM

static std::string toLower(std::string p_text)
{
	std::transform(p_text.begin(), p_text.end(), p_text.begin(), [](unsigned char p_character) { return (char)std::tolower(p_character); });
	return p_text;
}

// corner_radius and cornerRadius both become Corner radius.
static std::string toLabel(const std::string& p_name)
{
	std::string l_label;
	for (size_t i = 0; i < p_name.size(); i++)
	{
		const char l_character = p_name[i];
		if (l_character == '_')
		{
			l_label += l_label.empty() ? "" : " ";
		}
		else if (i > 0 && std::isupper((unsigned char)l_character) && std::islower((unsigned char)p_name[i - 1]))
		{
			l_label += std::string(" ") + (char)std::tolower(l_character);
		}
		else
		{
			l_label += l_label.empty() ? (char)std::toupper((unsigned char)l_character) : l_character;
		}
	}
	return l_label.empty() ? p_name : l_label;
}

// Whether an argument of an operation is what comes out of another shape, like d1 or distance.
static bool isDistance(const Argument& p_argument, size_t p_index)
{
	const std::string l_name = toLower(p_argument.m_name);
	return p_argument.m_type == "float" && p_argument.m_value.empty()
		&& (p_index == 0 || l_name.rfind("dist", 0) == 0 || l_name == "b" || l_name == "second" || l_name == "other"
			|| (l_name[0] == 'd' && (l_name.size() == 1 || std::isdigit((unsigned char)l_name[1]))));
}

// The numbers in something like vec3(1.0, 2.0, 0.5) or 2.0. A single one counts for all of them.
static std::vector<float> readNumbers(const std::string& p_value, size_t p_count, float p_otherwise)
{
	std::vector<float> l_numbers;
	const size_t l_bracket = p_value.find('(');
	const char* l_next = p_value.c_str() + (l_bracket == std::string::npos ? 0 : l_bracket + 1);
	while (*l_next && l_numbers.size() < p_count)
	{
		char* l_end = nullptr;
		const float l_number = std::strtof(l_next, &l_end);
		if (l_end == l_next)
		{
			l_next++;
			continue;
		}
		l_numbers.push_back(l_number);
		l_next = l_end;
	}
	if (p_value.find("true") != std::string::npos)
	{
		l_numbers.push_back(1.0f);
	}
	const float l_fill = l_numbers.size() == 1 ? l_numbers[0] : l_numbers.empty() ? p_otherwise : 0.0f;
	l_numbers.resize(p_count, l_fill);
	return l_numbers;
}

// Turns an argument into parameters. Returns false when nobody can set something like that.
static bool addParameters(Description& p_description, const Argument& p_argument)
{
	const std::string& l_type = p_argument.m_type;
	const std::string& l_name = p_argument.m_name;
	const std::string l_label = toLabel(l_name);
	std::vector<Parameter>& l_parameters = p_description.m_parameters;
	if (l_type == "float")
	{
		l_parameters.push_back(Parameter::number(l_name, l_label, readNumbers(p_argument.m_value, 1, 1.0f)[0]));
	}
	else if (l_type == "int")
	{
		l_parameters.push_back(Parameter::whole(l_name, l_label, (int)readNumbers(p_argument.m_value, 1, 3.0f)[0], 0, 100));
	}
	else if (l_type == "bool")
	{
		l_parameters.push_back(Parameter::toggle(l_name, l_label, readNumbers(p_argument.m_value, 1, 0.0f)[0] > 0.5f));
	}
	else if (l_type == "vec2")
	{
		const std::vector<float> l_numbers = readNumbers(p_argument.m_value, 2, 1.0f);
		l_parameters.push_back(Parameter::number(l_name + "_x", l_label + " x", l_numbers[0]));
		l_parameters.push_back(Parameter::number(l_name + "_y", l_label + " y", l_numbers[1]));
	}
	else if (l_type == "vec3")
	{
		const std::string l_lower = toLower(l_name);
		const bool l_isColor = l_lower.find("col") == 0 || l_lower.find("color") != std::string::npos || l_lower.find("colour") != std::string::npos || l_lower == "tint";
		const std::vector<float> l_numbers = readNumbers(p_argument.m_value, 3, 1.0f);
		l_parameters.push_back((l_isColor ? Parameter::color : Parameter::vector)(l_name, l_label, l_numbers[0], l_numbers[1], l_numbers[2]));
	}
	else
	{
		return false;
	}
	p_description.m_types.push_back(l_type);
	return true;
}

// Code that says what it is in comments, from before ProcSDF could read functions.
static bool readComments(const std::string& p_code, bool p_isMaterial, Description& p_description)
{
	std::string l_type, l_name;
	std::vector<std::string> l_inputs, l_vectors, l_numbers;
	std::istringstream l_lines(p_code);
	std::string l_line;
	while (std::getline(l_lines, l_line))
	{
		std::istringstream l_words(l_line);
		std::string l_slashes, l_key;
		if (!(l_words >> l_slashes >> l_key) || l_slashes != "//")
		{
			continue;
		}
		if (l_key == "type" || l_key == "name")
		{
			l_words >> (l_key == "type" ? l_type : l_name);
			continue;
		}
		std::vector<std::string>* const l_list = l_key == "input_pins" ? &l_inputs : l_key == "vec3_params" ? &l_vectors : l_key == "float_params" ? &l_numbers : nullptr;
		std::string l_value;
		while (l_list && l_words >> l_value)
		{
			l_list->push_back(l_value);
		}
	}
	const Kind l_kind = p_isMaterial ? Kind::SCATTER : l_type == "primitive" ? Kind::SHAPE : l_type == "operation" ? Kind::OPERATION : l_type == "transform" ? Kind::TRANSFORM : Kind::NONE;
	// The name is also the function that gets called, so there has to be one.
	if (l_name.empty() || l_kind == Kind::NONE || p_code.find(l_name + (p_isMaterial ? "_scatter" : "")) == std::string::npos)
	{
		return false;
	}

	p_description.m_kind = l_kind;
	p_description.m_name = l_name;
	p_description.m_inputs = l_inputs;
	if (l_kind == Kind::TRANSFORM && l_inputs.empty())
	{
		p_description.m_inputs = { "Shape" };
	}
	if (p_isMaterial)
	{
		p_description.m_parameters.push_back(Parameter::color("color", "Color", 1.0f, 0.0f, 0.0f));
		p_description.m_types.push_back("vec3");
	}
	// Most shapes would be invisible with 0.
	const float l_value = p_isMaterial ? 0.0f : 1.0f;
	for (const std::string& l_vector : l_vectors)
	{
		p_description.m_parameters.push_back(Parameter::vector(l_vector, l_vector, l_value, l_value, l_value));
		p_description.m_types.push_back(p_isMaterial ? "vec3" : "split");
	}
	for (const std::string& l_number : l_numbers)
	{
		p_description.m_parameters.push_back(Parameter::number(l_number, l_number, l_value));
		p_description.m_types.push_back("float");
	}
	return true;
}

// What is wrong with the brackets, or an empty string. The shader compiler would only complain about something much
// further down.
static std::string checkBrackets(const std::string& p_code)
{
	const std::string l_opening = "({[", l_closing = ")}]";
	std::vector<std::pair<char, int>> l_open;
	int l_line = 1;
	for (char l_character : p_code)
	{
		l_line += l_character == '\n';
		const size_t l_kind = l_closing.find(l_character);
		if (l_opening.find(l_character) != std::string::npos)
		{
			l_open.push_back({ l_character, l_line });
		}
		else if (l_kind != std::string::npos)
		{
			if (l_open.empty())
			{
				return "Line " + std::to_string(l_line) + ": there is a " + l_character + " too many.";
			}
			if (l_open.back().first != l_opening[l_kind])
			{
				break;
			}
			l_open.pop_back();
		}
	}
	return l_open.empty() ? "" : "Line " + std::to_string(l_open.back().second) + ": the " + l_open.back().first + " never gets closed.";
}

Description custom::describe(const std::string& p_code, bool p_isMaterial)
{
	Description l_description;
	const auto l_fail = [](const std::string& p_problem) {
		Description l_failed;
		l_failed.m_problem = p_problem;
		return l_failed;
	};
	const std::string l_code = withoutComments(p_code), l_problem = checkBrackets(l_code);
	if (!l_problem.empty())
	{
		return l_fail(l_problem);
	}
	if (readComments(p_code, p_isMaterial, l_description))
	{
		return l_description;
	}
	const std::vector<Function> l_functions = readContents(l_code).m_functions;
	if (l_functions.empty())
	{
		return l_fail(p_isMaterial ? "This needs a function, like vec3 Stripes(vec3 position, vec3 color) { ... }" : "This needs a function, like float Blob(vec3 position, float size) { ... }");
	}
	// GLSL wants helpers to come first, so the last one is what all of this is about.
	const Function& l_function = l_functions.back();
	const std::vector<Argument>& l_arguments = l_function.m_arguments;
	const std::string l_first = l_arguments.empty() ? "" : l_arguments[0].m_type;
	size_t l_used = 1;
	l_description.m_name = l_function.m_name;
	const std::string l_ending = "_scatter";
	if (l_function.m_type == "scatter_info" && l_arguments.size() >= 4 && l_function.m_name.size() > l_ending.size()
		&& l_function.m_name.compare(l_function.m_name.size() - l_ending.size(), l_ending.size(), l_ending) == 0)
	{
		l_description.m_kind = Kind::SCATTER;
		l_description.m_name.resize(l_function.m_name.size() - l_ending.size());
		l_used = 4;
	}
	else if (l_function.m_type == "vec3" && l_first == "vec3")
	{
		l_description.m_kind = p_isMaterial ? Kind::PATTERN : Kind::TRANSFORM;
		l_description.m_inputs = p_isMaterial ? std::vector<std::string>() : std::vector<std::string>{ "Shape" };
	}
	else if (l_function.m_type == "float" && (l_first == "vec3" || l_first == "vec2") && !p_isMaterial)
	{
		l_description.m_kind = Kind::SHAPE;
		l_description.m_isFlat = l_first == "vec2";
	}
	else if (l_function.m_type == "float" && l_first == "float" && !p_isMaterial)
	{
		l_description.m_kind = Kind::OPERATION;
		for (l_used = 0; l_used < l_arguments.size() && isDistance(l_arguments[l_used], l_used); l_used++)
		{
			l_description.m_inputs.push_back(toLabel(l_arguments[l_used].m_name));
		}
	}
	else
	{
		return l_fail(l_function.m_name + (p_isMaterial ? " should get a vec3 position first, and return a vec3, the color there." : " should get a vec3 position first, and return a float, the distance to the surface."));
	}

	for (size_t i = l_used; i < l_arguments.size(); i++)
	{
		if (l_arguments[i].m_name.empty())
		{
			return l_fail(l_function.m_name + " has a parameter without a name.");
		}
		if (!addParameters(l_description, l_arguments[i]))
		{
			return l_fail(l_arguments[i].m_name + " can't be a " + l_arguments[i].m_type + ". Use float, int, bool, vec2 or vec3.");
		}
	}
	if (l_description.m_isFlat)
	{
		l_description.m_parameters.push_back(Parameter::number("extrusion", "Depth", 0.5f, 0.0f, 1000.0f));
	}
	return l_description;
}

// FOR THE SHADER

std::string custom::getUniqueName(const std::string& p_function, const std::string& p_name, bool p_isMaterial)
{
	// Macros can't have two underscores in a row, and names like xy would also change parts of vectors.
	const bool l_isPart = p_function.size() >= 1 && p_function.size() <= 4 && (p_function.find_first_not_of("xyzw") == std::string::npos
		|| p_function.find_first_not_of("rgba") == std::string::npos || p_function.find_first_not_of("stpq") == std::string::npos);
	return l_isPart || p_function.find("__") != std::string::npos ? p_function : p_function + (p_isMaterial ? "OfMaterial" : "Of") + p_name;
}

std::string custom::withOriginalNames(const std::string& p_message, const std::string& p_name, bool p_isMaterial)
{
	const std::string l_ending = getUniqueName("", p_name, p_isMaterial);
	std::string l_message = p_message;
	for (size_t i = l_message.find(l_ending); i != std::string::npos; i = l_message.find(l_ending, i))
	{
		l_message.erase(i, l_ending.size());
	}
	return l_message;
}

std::string custom::explain(const std::string& p_message)
{
	// They look like this: 'size' : undeclared identifier
	const std::string l_separator = "' : ";
	const size_t l_end = p_message.find(l_separator);
	if (p_message.empty() || p_message[0] != '\'' || l_end == std::string::npos)
	{
		return p_message;
	}
	const std::string l_what = p_message.substr(1, l_end - 1), l_problem = p_message.substr(l_end + l_separator.size());
	const auto l_says = [&](const char* p_text) { return l_problem.find(p_text) != std::string::npos; };
	if (l_says("undeclared identifier"))
	{
		return l_what + " isn't defined.";
	}
	if (l_says("no matching overloaded function"))
	{
		return l_what + " doesn't exist, or doesn't take these values.";
	}
	if ((l_says("wrong operand types") || l_says("cannot convert")) && l_says(" int'") && l_says("float'"))
	{
		return "Whole numbers and decimals don't mix. Write 2.0 instead of 2.";
	}
	if (l_says("syntax error"))
	{
		return "Something is wrong before " + l_what + ". Maybe a ; or a bracket is missing.";
	}
	if (l_says("does not return a value"))
	{
		return l_problem.substr(l_problem.rfind(' ') + 1) + " has to return something.";
	}
	if (l_says("redefinition"))
	{
		return l_what + " is there twice.";
	}
	return p_message;
}

// Whether the code calls a function without defining it.
static bool isMissing(const std::string& p_code, const Contents& p_contents, const std::string& p_function)
{
	if (p_contents.m_names.count(p_function) || p_contents.m_macros.count(p_function))
	{
		return false;
	}
	for (size_t i = p_code.find(p_function); i != std::string::npos; i = p_code.find(p_function, i + 1))
	{
		const size_t l_next = p_code.find_first_not_of(" \t", i + p_function.size());
		if ((i == 0 || !isPartOfName(p_code[i - 1])) && l_next != std::string::npos && p_code[l_next] == '(')
		{
			return true;
		}
	}
	return false;
}

std::string custom::prepare(const std::string& p_code, const std::string& p_name, bool p_isMaterial, const std::string& p_line)
{
	const std::string l_withoutComments = withoutComments(p_code);
	const Contents l_contents = readContents(l_withoutComments);
	std::string l_code = p_code;
	for (const Function& l_function : l_contents.m_functions)
	{
		for (const Argument& l_argument : l_function.m_arguments)
		{
			// GLSL doesn't know about values behind parameters.
			for (size_t i = l_argument.m_start; i < l_argument.m_end; i++)
			{
				l_code[i] = l_code[i] == '\n' ? '\n' : ' ';
			}
		}
	}

	std::string l_start, l_end;
	const auto l_define = [&](const std::string& p_macro, const std::string& p_rest) {
		l_start += "#define " + p_macro + p_rest + "\n";
		l_end += "#undef " + p_macro + "\n";
	};
	for (const std::string& l_name : l_contents.m_names)
	{
		const std::string l_unique = getUniqueName(l_name, p_name, p_isMaterial);
		if (l_unique != l_name)
		{
			l_define(l_name, " " + l_unique);
		}
	}
	for (const std::string& l_macro : l_contents.m_macros)
	{
		l_end += "#undef " + l_macro + "\n";
	}
	// Code from the internet takes these for granted.
	if (isMissing(l_withoutComments, l_contents, "dot2"))
	{
		l_define("dot2", "(v) dot((v), (v))");
	}
	if (isMissing(l_withoutComments, l_contents, "ndot"))
	{
		l_define("ndot", "(a, b) ((a).x*(b).x - (a).y*(b).y)");
	}
	return "\n" + l_start + p_line + "\n" + l_code + "\n#line 1 0\n" + l_end;
}

std::string custom::getArguments(const std::vector<std::string>& p_types, const std::vector<std::string>& p_uniforms)
{
	std::string l_arguments;
	size_t l_uniform = 0;
	for (const std::string& l_type : p_types)
	{
		if (l_uniform >= p_uniforms.size())
		{
			break;
		}
		const std::string& l_name = p_uniforms[l_uniform++];
		if (l_type == "split")
		{
			l_arguments += ", " + l_name + ".x, " + l_name + ".y, " + l_name + ".z";
		}
		else if (l_type == "vec2" && l_uniform < p_uniforms.size())
		{
			l_arguments += ", vec2(" + l_name + ", " + p_uniforms[l_uniform++] + ")";
		}
		else
		{
			l_arguments += ", " + l_type + "(" + l_name + ")";
		}
	}
	return l_arguments;
}

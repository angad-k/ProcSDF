#pragma once
#include <sstream>
#include <string>
#include <vector>
#include "Common/logger.h"

namespace custom
{
	// What the comment lines at the top of a custom node or material file say about it:
	//   // type primitive
	//   // name Octahedron
	//   // float_params s
	struct Header
	{
		std::string type;
		std::string name;
		std::vector<std::string> inputPins;
		std::vector<std::string> vec3Params;
		std::vector<std::string> floatParams;

		// The name is also the function that gets called, so a file can't do without one.
		bool isValidMaterial() const
		{
			return !name.empty();
		}
		bool isValidNode() const
		{
			return !name.empty() && (type == "primitive" || type == "operation" || type == "transform");
		}
	};

	inline Header parseHeader(const std::string& p_fileContent)
	{
		Header l_header;
		std::istringstream l_lines(p_fileContent);
		std::string l_line;
		while (std::getline(l_lines, l_line))
		{
			std::istringstream l_words(l_line);
			std::string l_slashes, l_key;
			if (!(l_words >> l_slashes >> l_key) || l_slashes != "//")
			{
				continue;
			}

			std::vector<std::string> l_values;
			std::string l_value;
			while (l_words >> l_value)
			{
				l_values.push_back(l_value);
			}

			if (l_key == "type" || l_key == "name")
			{
				if (l_values.empty())
				{
					ERR(l_key + " should be followed by an argument.");
					continue;
				}
				(l_key == "type" ? l_header.type : l_header.name) = l_values[0];
			}
			else if (l_key == "input_pins")
			{
				l_header.inputPins.insert(l_header.inputPins.end(), l_values.begin(), l_values.end());
			}
			else if (l_key == "vec3_params")
			{
				l_header.vec3Params.insert(l_header.vec3Params.end(), l_values.begin(), l_values.end());
			}
			else if (l_key == "float_params")
			{
				l_header.floatParams.insert(l_header.floatParams.end(), l_values.begin(), l_values.end());
			}
		}
		return l_header;
	}
}

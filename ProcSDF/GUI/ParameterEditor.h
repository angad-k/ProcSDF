#pragma once
#include <vector>
#include "Common/parameter.h"

// The rows that people change parameters with, wherever those are: in nodes, materials or the settings of the scene.
namespace ParameterEditor
{
	// A label and a field for each. Fills the width that is available. The defaults are the same parameters as they are
	// in something new, so that people can go back to them.
	void draw(std::vector<Parameter>& p_parameters, const std::vector<Parameter>& p_defaults);
}

#pragma once
#include <vector>
#include "Common/parameter.h"

// The rows that people change parameters with, wherever those are: in nodes, materials or the settings of the scene.
namespace ParameterEditor
{
	// A label and a field for each. Fills the width that is available.
	void draw(std::vector<Parameter>& p_parameters);
}

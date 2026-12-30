#pragma once
#include <vector>
#include "Common/parameter.h"

// The rows that people change parameters with, wherever those are: in nodes, materials or the settings of the scene.
namespace ParameterEditor
{
	// A label and a field for each, and a wave that makes it move. Fills the width that is available. The defaults are the
	// same parameters as they are in something new, so that people can go back to them. Advanced settings shouldn't move.
	void draw(std::vector<Parameter>& p_parameters, const std::vector<Parameter>& p_defaults, bool p_canMove = true);
}

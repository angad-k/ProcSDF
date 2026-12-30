#pragma once
#include <vector>
#include "Common/parameter.h"
struct Node;

// What the shader needs to know about an object that shines, so that it can look for its light: the box around it and
// how much of that it fills. It changes along with the parameters.
std::vector<Uniform> getLampUniforms(const Node* p_object);

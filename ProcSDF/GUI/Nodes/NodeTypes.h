#pragma once
#include <string>
#include "GUI/Nodes/Node.h"

// A new node of one of the built-in types, by the name that it is saved under. nullptr when there is no such type.
Node* createNode(const std::string& p_nodeName);

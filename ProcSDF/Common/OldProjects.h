#pragma once
#include <json/json.h>

// Turns a project of version 1 or 2 into what version 3 would have saved, so that nothing else has to know about them.
// Throws a std::exception when something doesn't make sense.
Json::Value upgradeProject(const Json::Value& p_old, int p_version);

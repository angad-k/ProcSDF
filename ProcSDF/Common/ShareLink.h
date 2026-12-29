#pragma once
#include <string>

// Makes a scene small enough for a link.
namespace ShareLink
{
	// Only uses characters that can go into a link as they are.
	std::string pack(const std::string& p_text);
	// Empty when something is wrong with it, for instance because the end is missing.
	std::string unpack(const std::string& p_packed);
}

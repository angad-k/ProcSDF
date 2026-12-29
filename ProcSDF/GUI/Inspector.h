#pragma once
#include <string>

// Everything about the scene that isn't in the node editor.
class Inspector
{
private:
	static Inspector* s_inspector;
public:
	static Inspector* getSingleton() {
		if (!s_inspector)
		{
			s_inspector = new Inspector();
		}
		return s_inspector;
	}

	void draw();

	// Adds the custom node or material in a GLSL file.
	static void openCode(const std::string& p_fileName, const std::string& p_code);
};
#pragma once
#include <map>
#include <set>
#include <string>
#include "ImGUI/imgui.h"
#include "Common/gl.h"
#include "Common/parameter.h"

// A texture with the outlines of all texts in the scene, for the Text function in shapes.fs. Every pixel has the
// distance to the nearest edge, in pixels, and is negative inside of a letter. Every text has a strip of its own.
class TextAtlas
{
private:
	static TextAtlas* s_textAtlas;

	struct Place
	{
		int m_firstRow = 0;
		int m_width = 0;
		// How many pixels the letters are high.
		float m_letterSize = 1.0f;
	};
	GLuint m_texture = 0;
	std::set<std::string> m_texts;
	std::map<std::string, Place> m_places;

	void draw();

	TextAtlas();
public:
	static TextAtlas* getSingleton() {
		if (!s_textAtlas)
		{
			s_textAtlas = new TextAtlas();
		}
		return s_textAtlas;
	}

	// Draws it again when the scene has other texts than the last time. Returns whether it did.
	bool update();
	// Whether there was no room for a text. It doesn't show then.
	bool isMissing(const std::string& p_text) const;
	// Says that some are missing, or is empty.
	std::string getWarning() const;
	// Lets a program that is in use read it.
	void bind(GLuint p_program) const;
	// Where a text is, for the shader.
	Uniform getPlace(const std::string& p_uniformName, const std::string& p_text) const;
	// How much room a text needs to both sides and up and down, when its capital letters are 1 high.
	static ImVec2 getReach(const std::string& p_text);
	// Whether the fonts have every character of a text. The others are just missing in the picture.
	static bool hasLetters(const std::string& p_text);
};
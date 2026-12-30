#include "Rendering/TextAtlas.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include "GUI/Fonts.h"
#include "Scene/Scene.h"

// ImGui has this library too, but keeps it to itself.
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include "ImGUI/imstb_truetype.h"
#ifdef __clang__
#pragma clang diagnostic pop
#endif

// shapes.fs has the first one of these too.
static const int STRIP_HEIGHT = 160;
static const int PADDING = 14;
// How far from a letter the distances go, in pixels.
static const float REACH = 24.0f;
// Of this font, in its own units.
static const float CAPITAL_HEIGHT = 705.0f;
static const int WIDTH_LIMIT = 2048;
static const int STRIP_LIMIT = 24;
// The renderer uses the ones below.
static const int TEXTURE_UNIT = 2;

TextAtlas* TextAtlas::s_textAtlas = nullptr;

TextAtlas::TextAtlas()
{
	glGenTextures(1, &m_texture);
	draw();
}

bool TextAtlas::update()
{
	std::set<std::string> l_texts;
	for (const Node* l_node : Scene::getSingleton()->m_nodes)
	{
		if (l_node->m_type->m_hasText)
		{
			l_texts.insert(l_node->m_text);
		}
	}
	if (l_texts == m_texts)
	{
		return false;
	}
	m_texts = l_texts;
	draw();
	return true;
}

bool TextAtlas::isMissing(const std::string& p_text) const
{
	return m_texts.count(p_text) && !m_places.count(p_text);
}

std::string TextAtlas::getWarning() const
{
	return m_places.size() == m_texts.size() ? "" : "Some 3D texts are missing, because a scene only has room for " + std::to_string(STRIP_LIMIT) + " different ones.";
}

static std::vector<int> getCharacters(const std::string& p_text)
{
	std::vector<int> l_characters;
	for (size_t i = 0; i < p_text.size();)
	{
		const unsigned char l_first = p_text[i++];
		int l_count = l_first >= 0xF0 ? 3 : l_first >= 0xE0 ? 2 : l_first >= 0xC0 ? 1 : 0;
		int l_character = l_count == 3 ? l_first & 0x07 : l_count == 2 ? l_first & 0x0F : l_count == 1 ? l_first & 0x1F : l_first;
		for (; l_count > 0 && i < p_text.size(); l_count--)
		{
			l_character = (l_character << 6) | (p_text[i++] & 0x3F);
		}
		l_characters.push_back(l_character);
	}
	return l_characters;
}

struct Line
{
	float m_x, m_y;
	float m_endX, m_endY;
};

// The outlines of a text as short lines, in pixels from the lower left corner of its strip.
static std::vector<Line> getOutlines(const stbtt_fontinfo& p_font, const std::vector<int>& p_characters, float p_scale)
{
	std::vector<Line> l_lines;
	const auto l_add = [&](const float* p_from, const float* p_to) {
		if (p_from[0] != p_to[0] || p_from[1] != p_to[1])
		{
			l_lines.push_back({ p_from[0], p_from[1], p_to[0], p_to[1] });
		}
	};
	float l_x = (float)PADDING;
	// The middle of the capital letters goes to the middle of the strip.
	const float l_y = 0.5f * (STRIP_HEIGHT - CAPITAL_HEIGHT * p_scale);
	for (int l_character : p_characters)
	{
		const int l_glyph = stbtt_FindGlyphIndex(&p_font, l_character);
		stbtt_vertex* l_corners = nullptr;
		const int l_count = stbtt_GetGlyphShape(&p_font, l_glyph, &l_corners);
		float l_last[2] = {};
		for (int i = 0; i < l_count; i++)
		{
			const stbtt_vertex& l_corner = l_corners[i];
			const float l_next[2] = { l_x + l_corner.x * p_scale, l_y + l_corner.y * p_scale };
			if (l_corner.type == STBTT_vline)
			{
				l_add(l_last, l_next);
			}
			else if (l_corner.type == STBTT_vcurve)
			{
				const float l_control[2] = { l_x + l_corner.cx * p_scale, l_y + l_corner.cy * p_scale };
				const float l_bend = std::hypot(l_last[0] - 2.0f * l_control[0] + l_next[0], l_last[1] - 2.0f * l_control[1] + l_next[1]);
				// Enough of them that none is further than 0.01 pixels from the curve.
				const int l_parts = std::max((int)std::ceil(std::sqrt(l_bend / 0.04f)), 1);
				float l_from[2] = { l_last[0], l_last[1] };
				for (int j = 1; j <= l_parts; j++)
				{
					const float l_part = (float)j / l_parts, l_rest = 1.0f - l_part;
					float l_to[2];
					for (int k = 0; k < 2; k++)
					{
						l_to[k] = l_rest * l_rest * l_last[k] + 2.0f * l_rest * l_part * l_control[k] + l_part * l_part * l_next[k];
					}
					l_add(l_from, l_to);
					std::copy_n(l_to, 2, l_from);
				}
			}
			std::copy_n(l_next, 2, l_last);
		}
		stbtt_FreeShape(&p_font, l_corners);
		int l_advance, l_bearing;
		stbtt_GetGlyphHMetrics(&p_font, l_glyph, &l_advance, &l_bearing);
		l_x += l_advance * p_scale;
	}
	return l_lines;
}

// How far the middle of every pixel is from the outlines, but never more than REACH.
static std::vector<float> measure(const std::vector<Line>& p_outlines, int p_width)
{
	std::vector<float> l_squares((size_t)p_width * STRIP_HEIGHT, REACH * REACH);
	std::vector<int> l_crossings(l_squares.size(), 0);
	for (const Line& l_line : p_outlines)
	{
		const float l_width = l_line.m_endX - l_line.m_x, l_height = l_line.m_endY - l_line.m_y;
		const float l_scale = 1.0f / (l_width * l_width + l_height * l_height);
		const int l_left = std::max((int)std::floor(std::min(l_line.m_x, l_line.m_endX) - REACH), 0);
		const int l_right = std::min((int)std::ceil(std::max(l_line.m_x, l_line.m_endX) + REACH), p_width);
		const int l_low = std::max((int)std::floor(std::min(l_line.m_y, l_line.m_endY) - REACH), 0);
		const int l_high = std::min((int)std::ceil(std::max(l_line.m_y, l_line.m_endY) + REACH), STRIP_HEIGHT);
		for (int y = l_low; y < l_high; y++)
		{
			const float l_up = y + 0.5f - l_line.m_y;
			for (int x = l_left; x < l_right; x++)
			{
				const float l_across = x + 0.5f - l_line.m_x;
				const float l_part = std::min(std::max((l_across * l_width + l_up * l_height) * l_scale, 0.0f), 1.0f);
				const float l_x = l_across - l_part * l_width, l_y = l_up - l_part * l_height;
				float& l_square = l_squares[(size_t)y * p_width + x];
				l_square = std::min(l_square, l_x * l_x + l_y * l_y);
			}
			// Mark the first pixel to the right of the line in every row that it crosses.
			if ((l_up >= 0.0f) != (l_up >= l_height))
			{
				const int l_column = std::max((int)std::ceil(l_line.m_x + l_up * l_width / l_height - 0.5f), 0);
				if (l_column < p_width)
				{
					l_crossings[(size_t)y * p_width + l_column] += l_height > 0.0f ? 1 : -1;
				}
			}
		}
	}

	// Inside is where lines were crossed more often in one direction than in the other.
	std::vector<float> l_distances(l_squares.size());
	for (int y = 0; y < STRIP_HEIGHT; y++)
	{
		int l_turns = 0;
		for (int x = 0; x < p_width; x++)
		{
			const size_t l_pixel = (size_t)y * p_width + x;
			l_turns += l_crossings[l_pixel];
			l_distances[l_pixel] = (l_turns ? -1.0f : 1.0f) * std::sqrt(l_squares[l_pixel]);
		}
	}
	return l_distances;
}

static const stbtt_fontinfo& getFont()
{
	static const stbtt_fontinfo s_font = []() {
		stbtt_fontinfo l_font;
		stbtt_InitFont(&l_font, fonts::NUNITO_BOLD, 0);
		return l_font;
	}();
	return s_font;
}

// How long a text is, in the units of the font.
static float getLength(const std::vector<int>& p_characters)
{
	float l_length = 0.0f;
	for (int l_character : p_characters)
	{
		int l_advance, l_bearing;
		stbtt_GetGlyphHMetrics(&getFont(), stbtt_FindGlyphIndex(&getFont(), l_character), &l_advance, &l_bearing);
		l_length += (float)l_advance;
	}
	return l_length;
}

// How many pixels a unit of the font gets. Long texts get fewer, so that they fit.
static float getPixelScale(float p_length)
{
	const float l_fullScale = stbtt_ScaleForPixelHeight(&getFont(), STRIP_HEIGHT - 2.0f * PADDING);
	return std::min(l_fullScale, (WIDTH_LIMIT - 2.0f * PADDING) / std::max(p_length, 1.0f));
}

ImVec2 TextAtlas::getReach(const std::string& p_text)
{
	const float l_length = getLength(getCharacters(p_text));
	const float l_letterSize = CAPITAL_HEIGHT * getPixelScale(l_length);
	return ImVec2(0.5f * l_length / CAPITAL_HEIGHT + PADDING / l_letterSize, 0.5f * STRIP_HEIGHT / l_letterSize);
}

bool TextAtlas::hasLetters(const std::string& p_text)
{
	const std::vector<int> l_characters = getCharacters(p_text);
	return std::all_of(l_characters.begin(), l_characters.end(), [](int p_character) { return stbtt_FindGlyphIndex(&getFont(), p_character) != 0; });
}

void TextAtlas::draw()
{
	m_places.clear();
	std::vector<std::vector<float>> l_strips;
	int l_width = 1;
	for (const std::string& l_text : m_texts)
	{
		if ((int)l_strips.size() == STRIP_LIMIT)
		{
			break;
		}
		const std::vector<int> l_characters = getCharacters(l_text);
		const float l_length = getLength(l_characters), l_scale = getPixelScale(l_length);
		Place l_place;
		l_place.m_firstRow = (int)l_strips.size() * STRIP_HEIGHT;
		l_place.m_width = std::min((int)std::ceil(l_length * l_scale) + 2 * PADDING, WIDTH_LIMIT);
		l_place.m_letterSize = CAPITAL_HEIGHT * l_scale;
		l_strips.push_back(measure(getOutlines(getFont(), l_characters, l_scale), l_place.m_width));
		l_width = std::max(l_width, l_place.m_width);
		m_places[l_text] = l_place;
	}

	const int l_height = std::max((int)l_strips.size(), 1) * STRIP_HEIGHT;
	std::vector<float> l_pixels((size_t)l_width * l_height, REACH);
	for (size_t l_strip = 0; l_strip < l_strips.size(); l_strip++)
	{
		const int l_stripWidth = (int)(l_strips[l_strip].size() / STRIP_HEIGHT);
		for (int y = 0; y < STRIP_HEIGHT; y++)
		{
			std::copy_n(l_strips[l_strip].begin() + (size_t)y * l_stripWidth, l_stripWidth, l_pixels.begin() + (l_strip * STRIP_HEIGHT + y) * l_width);
		}
	}

	glActiveTexture(GL_TEXTURE0 + TEXTURE_UNIT);
	glBindTexture(GL_TEXTURE_2D, m_texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, l_width, l_height, 0, GL_RED, GL_FLOAT, l_pixels.data());
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glActiveTexture(GL_TEXTURE0);
}

void TextAtlas::bind(GLuint p_program) const
{
	glActiveTexture(GL_TEXTURE0 + TEXTURE_UNIT);
	glBindTexture(GL_TEXTURE_2D, m_texture);
	glActiveTexture(GL_TEXTURE0);
	glUniform1i(glGetUniformLocation(p_program, "u_texts"), TEXTURE_UNIT);
}

Uniform TextAtlas::getPlace(const std::string& p_uniformName, const std::string& p_text) const
{
	const auto l_place = m_places.find(p_text);
	// The first pixels of a strip are empty, which is what a text without a place should look like.
	return l_place == m_places.end() ? Uniform(p_uniformName, 0.0f, 4.0f, 1.0f)
		: Uniform(p_uniformName, (float)l_place->second.m_firstRow, (float)l_place->second.m_width, l_place->second.m_letterSize);
}
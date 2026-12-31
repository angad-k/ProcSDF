#include "Rendering/TextAtlas.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>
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
// Of Nunito, in its own units. Everything about texts that isn't in pixels is in these.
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

// FONTS

// A text can mix them. Every character comes from the first one that has it.
struct Font
{
	stbtt_fontinfo m_info;
	// Makes signs look equally big next to each other, and says how much higher the letters stand.
	float m_scale;
	float m_rise;
};
static const int DEVANAGARI = 1;

static const std::vector<Font>& getFonts()
{
	static const std::vector<Font> s_fonts = []() {
		std::vector<Font> l_fonts = {
			{ {}, 1.0f, 0.0f },
			// The line on top of the letters is as high as the capital letters.
			{ {}, 2.283f, 0.0f },
			// A bit taller than capital letters, with the same middle.
			{ {}, 1.86f, 25.0f },
		};
		stbtt_InitFont(&l_fonts[0].m_info, fonts::NUNITO_BOLD, 0);
		stbtt_InitFont(&l_fonts[DEVANAGARI].m_info, fonts::BALOO_BOLD, 0);
		stbtt_InitFont(&l_fonts[2].m_info, fonts::MPLUS_BOLD, 0);
		return l_fonts;
	}();
	return s_fonts;
}

// The number of the font that has a character, or -1.
static int findFont(int p_character)
{
	const std::vector<Font>& l_fonts = getFonts();
	for (int i = 0; i < (int)l_fonts.size(); i++)
	{
		if (stbtt_FindGlyphIndex(&l_fonts[i].m_info, p_character) != 0)
		{
			return i;
		}
	}
	return -1;
}

struct Letter
{
	int m_font;
	int m_glyph;
	// How far it moves the next one, and how much further to the right it is drawn itself.
	float m_advance;
	float m_offset = 0.0f;
	bool m_isBow = false;
	bool m_isHalf = false;
};

static Letter getLetter(int p_character)
{
	Letter l_letter;
	// Without a letter there is just some space.
	l_letter.m_font = std::max(findFont(p_character), 0);
	const Font& l_font = getFonts()[l_letter.m_font];
	l_letter.m_glyph = stbtt_FindGlyphIndex(&l_font.m_info, p_character);
	int l_advance, l_bearing;
	stbtt_GetGlyphHMetrics(&l_font.m_info, l_letter.m_glyph, &l_advance, &l_bearing);
	l_letter.m_advance = l_advance * l_font.m_scale;
	return l_letter;
}

// HINDI
// Just enough of its rules for words to look right. The order and shape of letters depends on the ones around them.

static const int VIRAMA = 0x94D, NUKTA = 0x93C, RA = 0x930, VOWEL_I = 0x93F, BINDU = 0x902, NO_JOINER = 0x200C, JOINER = 0x200D;
// The font has shapes without a character of their own from here on. First the hook that an r turns into before other
// letters, then a dot next to the vowel sign i, then that sign with a longer and longer bow, then the combinations below.
static const int HOOK = 0xF000, DOT_NEXT_TO_BOW = 0xF001, FIRST_BOW = 0xF002, BOWS = 9, FIRST_COMBINATION = FIRST_BOW + BOWS;
static const std::u16string_view COMBINATIONS[] = {
	// Marks that would be on top of each other.
	u"\u0947\u0902", u"\u0948\u0902", u"\u0940\u0902", u"\u094B\u0902", u"\u094C\u0902", u"\u0947\uF000", u"\u0940\uF000", u"\u094B\uF000",
	u"\uF000\u0902", u"\u0947\uF000\u0902", u"\u0940\uF000\u0902", u"\u094B\uF000\u0902",
	// Letters without room for a vowel sign below them.
	u"\u0930\u0941", u"\u0930\u0942", u"\u0926\u0941", u"\u0926\u0942", u"\u0926\u0943", u"\u0939\u0941", u"\u0939\u0942", u"\u0939\u0943",
	// Letters that become a new one together.
	u"\u0915\u094D\u0937", u"\u091C\u094D\u091E", u"\u0926\u094D\u0926", u"\u0926\u094D\u0927", u"\u0926\u094D\u092D", u"\u0926\u094D\u092E",
	u"\u0926\u094D\u092F", u"\u0926\u094D\u0935", u"\u091F\u094D\u091F", u"\u091F\u094D\u0920", u"\u0921\u094D\u0921", u"\u0939\u094D\u0928",
	u"\u0939\u094D\u092E", u"\u0939\u094D\u092F", u"\u0939\u094D\u0935", u"\u0915\u094D\u0924", u"\u0924\u094D\u0924",
	// With an r after them. The last one is a mark for those that aren't here.
	u"\u0915\u094D\u0930", u"\u0916\u094D\u0930", u"\u0917\u094D\u0930", u"\u0918\u094D\u0930", u"\u091C\u094D\u0930", u"\u0924\u094D\u0930",
	u"\u0925\u094D\u0930", u"\u0926\u094D\u0930", u"\u0927\u094D\u0930", u"\u0928\u094D\u0930", u"\u092A\u094D\u0930", u"\u092B\u094D\u0930",
	u"\u092C\u094D\u0930", u"\u092D\u094D\u0930", u"\u092E\u094D\u0930", u"\u0935\u094D\u0930", u"\u0936\u094D\u0930", u"\u0938\u094D\u0930",
	u"\u0939\u094D\u0930", u"\u095E\u094D\u0930", u"\u094D\u0930",
	// The halves that are left of letters before other ones.
	u"\u0915\u094D", u"\u0916\u094D", u"\u0917\u094D", u"\u0918\u094D", u"\u091A\u094D", u"\u091C\u094D", u"\u091D\u094D", u"\u091E\u094D",
	u"\u0923\u094D", u"\u0924\u094D", u"\u0925\u094D", u"\u0927\u094D", u"\u0928\u094D", u"\u092A\u094D", u"\u092B\u094D", u"\u092C\u094D",
	u"\u092D\u094D", u"\u092E\u094D", u"\u092F\u094D", u"\u0932\u094D", u"\u0933\u094D", u"\u0935\u094D", u"\u0936\u094D", u"\u0937\u094D",
	u"\u0938\u094D", u"\u0958\u094D", u"\u0959\u094D", u"\u095A\u094D", u"\u095B\u094D", u"\u095E\u094D",
	u"\u0915\u094D\u0937\u094D", u"\u0924\u094D\u0930\u094D", u"\u0936\u094D\u0930\u094D",
};

static bool isConsonant(int p_character)
{
	return (p_character >= 0x915 && p_character <= 0x939) || (p_character >= 0x958 && p_character <= 0x95F);
}

static bool isVowelSign(int p_character)
{
	return p_character >= 0x93E && p_character <= 0x94C;
}

// Letters with a dot can be one character or two. This makes one out of those that the font has.
static std::vector<int> joinDots(const std::vector<int>& p_characters)
{
	static const std::u16string_view s_plain = u"\u0915\u0916\u0917\u091C\u0921\u0922\u092B\u092F\u0928\u0930\u0933";
	static const std::u16string_view s_dotted = u"\u0958\u0959\u095A\u095B\u095C\u095D\u095E\u095F\u0929\u0931\u0934";
	std::vector<int> l_joined;
	for (int l_character : p_characters)
	{
		const size_t l_index = l_character == NUKTA && !l_joined.empty() ? s_plain.find((char16_t)l_joined.back()) : std::u16string_view::npos;
		if (l_index != std::u16string_view::npos && l_joined.back() <= 0xFFFF)
		{
			l_joined.back() = s_dotted[l_index];
		}
		else
		{
			l_joined.push_back(l_character);
		}
	}
	return l_joined;
}

// From the order in which people say the letters to the one in which they stand next to each other.
static std::vector<int> reorder(const std::vector<int>& p_characters)
{
	const int l_count = (int)p_characters.size();
	const auto l_get = [&](int p_index) { return p_index < l_count ? p_characters[p_index] : 0; };
	std::vector<int> l_ordered;
	for (int i = 0; i < l_count;)
	{
		if (!isConsonant(p_characters[i]))
		{
			l_ordered.push_back(p_characters[i++]);
			continue;
		}
		// All consonants up to the next vowel.
		int l_end = i;
		while (true)
		{
			l_end += l_get(l_end + 1) == NUKTA ? 2 : 1;
			const int l_next = l_end + (l_get(l_end + 1) == JOINER ? 2 : 1);
			if (l_get(l_end) != VIRAMA || !isConsonant(l_get(l_next)))
			{
				break;
			}
			l_end = l_next;
		}
		const bool l_hasHook = p_characters[i] == RA && l_get(i + 1) == VIRAMA && isConsonant(l_get(i + 2)) && l_end > i + 2;
		const bool l_hasBow = l_get(l_end) == VOWEL_I;
		if (l_hasBow)
		{
			l_ordered.push_back(VOWEL_I);
		}
		l_ordered.insert(l_ordered.end(), p_characters.begin() + i + (l_hasHook ? 2 : 0), p_characters.begin() + l_end);
		i = l_end + (l_hasBow ? 1 : 0);
		while (isVowelSign(l_get(i)))
		{
			l_ordered.push_back(p_characters[i++]);
		}
		if (l_hasHook)
		{
			l_ordered.push_back(HOOK);
		}
		else if (l_hasBow && l_get(i) == BINDU)
		{
			l_ordered.push_back(DOT_NEXT_TO_BOW);
			i++;
		}
	}
	return l_ordered;
}

static std::vector<int> combine(const std::vector<int>& p_characters)
{
	std::vector<int> l_combined;
	for (size_t i = 0; i < p_characters.size();)
	{
		int l_character = p_characters[i];
		size_t l_length = 1;
		for (size_t j = 0; j < std::size(COMBINATIONS); j++)
		{
			const std::u16string_view l_parts = COMBINATIONS[j];
			const size_t l_end = i + l_parts.size();
			if (l_parts.size() <= l_length || l_end > p_characters.size() || !std::equal(l_parts.begin(), l_parts.end(), p_characters.begin() + i))
			{
				continue;
			}
			// At the end of a word a letter stays whole.
			if (l_parts.back() != VIRAMA || (l_end < p_characters.size() && (isConsonant(p_characters[l_end]) || p_characters[l_end] == JOINER)))
			{
				l_character = FIRST_COMBINATION + (int)j;
				l_length = l_parts.size();
			}
		}
		l_combined.push_back(l_character);
		i += l_length;
	}
	return l_combined;
}

// How much further to the right a mark is because of the letter before it.
static float getShift(const Letter& p_letter, const Letter& p_mark)
{
	const Font& l_font = getFonts()[DEVANAGARI];
	return p_letter.m_font == DEVANAGARI ? stbtt_GetGlyphKernAdvance(&l_font.m_info, p_letter.m_glyph, p_mark.m_glyph) * l_font.m_scale : 0.0f;
}

// Gives the vowel sign i the bow that ends closest to where marks go on the letters after it.
static void stretchBow(std::vector<Letter>& p_letters, size_t p_index)
{
	const Font& l_font = getFonts()[DEVANAGARI];
	// From where the font puts marks to where the bow should end.
	const float l_gap = 57.0f * l_font.m_scale;
	float l_end = p_letters[p_index].m_advance, l_target = 0.0f;
	// The others are parts of letters, up to the first whole one.
	for (size_t i = p_index + 1; i < p_letters.size() && p_letters[i].m_font == DEVANAGARI; i++)
	{
		l_end += p_letters[i].m_advance;
		l_target = l_end + getShift(p_letters[i], getLetter(BINDU)) - l_gap;
		if (!p_letters[i].m_isHalf)
		{
			break;
		}
	}
	float l_best = 0.0f;
	for (int l_character = FIRST_BOW - 1; l_character < FIRST_BOW + BOWS; l_character++)
	{
		const Letter l_bow = getLetter(l_character < FIRST_BOW ? VOWEL_I : l_character);
		int l_left, l_low, l_right, l_high;
		stbtt_GetGlyphBox(&l_font.m_info, l_bow.m_glyph, &l_left, &l_low, &l_right, &l_high);
		const float l_difference = std::abs(l_right * l_font.m_scale - l_target);
		if (l_character < FIRST_BOW || l_difference < l_best)
		{
			l_best = l_difference;
			p_letters[p_index].m_glyph = l_bow.m_glyph;
		}
	}
}

// LAYOUT

struct Layout
{
	std::vector<Letter> m_letters;
	// How far from the left end the first letter starts, and how long everything is.
	float m_start = 0.0f;
	float m_length = 0.0f;
};

static Layout arrange(const std::string& p_text)
{
	Layout l_layout;
	std::vector<int> l_characters = getCharacters(p_text);
	const bool l_isHindi = std::any_of(l_characters.begin(), l_characters.end(), [](int p_character) { return p_character >= 0x900 && p_character < 0x980; });
	if (l_isHindi)
	{
		l_characters = combine(reorder(joinDots(l_characters)));
	}
	std::vector<Letter>& l_letters = l_layout.m_letters;
	for (int l_character : l_characters)
	{
		// These only say how the characters next to them look.
		if (l_character == NO_JOINER || l_character == JOINER)
		{
			continue;
		}
		Letter l_letter = getLetter(l_character);
		l_letter.m_isBow = l_character == VOWEL_I;
		l_letter.m_isHalf = l_character >= FIRST_COMBINATION && l_character < FIRST_COMBINATION + (int)std::size(COMBINATIONS) && COMBINATIONS[l_character - FIRST_COMBINATION].back() == VIRAMA;
		l_letters.push_back(l_letter);
	}

	const Letter* l_last = nullptr;
	// Marks can stick out at both ends. A bit of that fits into the empty pixels around a text.
	const float l_overhang = 100.0f;
	float l_right = 0.0f;
	for (size_t i = 0; i < l_letters.size(); i++)
	{
		Letter& l_letter = l_letters[i];
		if (l_letter.m_font == DEVANAGARI)
		{
			if (l_letter.m_isBow)
			{
				stretchBow(l_letters, i);
			}
			if (l_letter.m_advance == 0.0f && l_last)
			{
				l_letter.m_offset = getShift(*l_last, l_letter);
			}
			const Font& l_font = getFonts()[DEVANAGARI];
			int l_box[4] = {};
			stbtt_GetGlyphBox(&l_font.m_info, l_letter.m_glyph, &l_box[0], &l_box[1], &l_box[2], &l_box[3]);
			const float l_origin = l_layout.m_length + l_letter.m_offset;
			l_layout.m_start = std::max(l_layout.m_start, -l_origin - l_box[0] * l_font.m_scale - l_overhang);
			l_right = std::max(l_right, l_origin + l_box[2] * l_font.m_scale - l_overhang);
		}
		l_layout.m_length += l_letter.m_advance;
		if (l_letter.m_advance > 0.0f)
		{
			l_last = &l_letter;
		}
	}
	l_layout.m_length = std::max(l_layout.m_length, l_right) + l_layout.m_start;
	return l_layout;
}

// OUTLINES

struct Line
{
	float m_x, m_y;
	float m_endX, m_endY;
	// Which letter of the text it belongs to.
	int m_letter;
};

// The outlines of a text as short lines, in pixels from the lower left corner of its strip.
static std::vector<Line> getOutlines(const Layout& p_layout, float p_pixelScale)
{
	std::vector<Line> l_lines;
	int l_index = 0;
	const auto l_add = [&](const float* p_from, const float* p_to) {
		if (p_from[0] != p_to[0] || p_from[1] != p_to[1])
		{
			l_lines.push_back({ p_from[0], p_from[1], p_to[0], p_to[1], l_index });
		}
	};
	float l_left = PADDING + p_layout.m_start * p_pixelScale;
	for (const Letter& l_letter : p_layout.m_letters)
	{
		const Font& l_font = getFonts()[l_letter.m_font];
		const float l_scale = l_font.m_scale * p_pixelScale;
		const float l_x = l_left + l_letter.m_offset * p_pixelScale;
		// The middle of the capital letters goes to the middle of the strip.
		const float l_y = 0.5f * (STRIP_HEIGHT - CAPITAL_HEIGHT * p_pixelScale) + l_font.m_rise * p_pixelScale;
		stbtt_vertex* l_corners = nullptr;
		const int l_count = stbtt_GetGlyphShape(&l_font.m_info, l_letter.m_glyph, &l_corners);
		float l_last[2] = {};
		for (int i = 0; i < l_count; i++)
		{
			const stbtt_vertex& l_corner = l_corners[i];
			const float l_next[2] = { l_x + l_corner.x * l_scale, l_y + l_corner.y * l_scale };
			if (l_corner.type == STBTT_vline)
			{
				l_add(l_last, l_next);
			}
			else if (l_corner.type == STBTT_vcurve)
			{
				const float l_control[2] = { l_x + l_corner.cx * l_scale, l_y + l_corner.cy * l_scale };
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
		stbtt_FreeShape(&l_font.m_info, l_corners);
		l_left += l_letter.m_advance * p_pixelScale;
		l_index++;
	}
	return l_lines;
}

// Hindi letters run into each other. This leaves out the parts of their outlines that are inside of another letter, because
// the surface isn't there.
static std::vector<Line> removeInside(const std::vector<Line>& p_outlines, const Layout& p_layout)
{
	struct Box
	{
		float m_left = 1e9f, m_low = 1e9f, m_right = -1e9f, m_high = -1e9f;
		std::vector<Line> m_lines;
	};
	std::vector<Box> l_boxes(p_layout.m_letters.size());
	for (const Line& l_line : p_outlines)
	{
		Box& l_box = l_boxes[l_line.m_letter];
		l_box.m_left = std::min({ l_box.m_left, l_line.m_x, l_line.m_endX });
		l_box.m_right = std::max({ l_box.m_right, l_line.m_x, l_line.m_endX });
		l_box.m_low = std::min({ l_box.m_low, l_line.m_y, l_line.m_endY });
		l_box.m_high = std::max({ l_box.m_high, l_line.m_y, l_line.m_endY });
		l_box.m_lines.push_back(l_line);
	}

	const auto l_isInside = [](const Box& p_box, float p_x, float p_y) {
		if (p_x <= p_box.m_left || p_x >= p_box.m_right || p_y <= p_box.m_low || p_y >= p_box.m_high)
		{
			return false;
		}
		int l_turns = 0;
		for (const Line& l_line : p_box.m_lines)
		{
			const float l_width = l_line.m_endX - l_line.m_x, l_height = l_line.m_endY - l_line.m_y;
			const float l_across = p_x - l_line.m_x, l_up = p_y - l_line.m_y;
			const float l_part = std::min(std::max((l_across * l_width + l_up * l_height) / (l_width * l_width + l_height * l_height), 0.0f), 1.0f);
			// Where two outlines are the same, one of them has to stay. It doesn't matter if it is both.
			if (std::hypot(l_across - l_part * l_width, l_up - l_part * l_height) < 0.02f)
			{
				return false;
			}
			if ((l_up >= 0.0f) != (l_up >= l_height) && l_line.m_x + l_up * l_width / l_height < p_x)
			{
				l_turns += l_height > 0.0f ? 1 : -1;
			}
		}
		return l_turns != 0;
	};

	std::vector<Line> l_kept;
	for (const Line& l_line : p_outlines)
	{
		std::vector<const Box*> l_near;
		for (size_t i = 0; i < l_boxes.size(); i++)
		{
			const Box& l_box = l_boxes[i];
			if ((int)i != l_line.m_letter && p_layout.m_letters[i].m_font == DEVANAGARI
				&& std::min(l_line.m_x, l_line.m_endX) < l_box.m_right && std::max(l_line.m_x, l_line.m_endX) > l_box.m_left
				&& std::min(l_line.m_y, l_line.m_endY) < l_box.m_high && std::max(l_line.m_y, l_line.m_endY) > l_box.m_low)
			{
				l_near.push_back(&l_box);
			}
		}
		if (l_near.empty())
		{
			l_kept.push_back(l_line);
			continue;
		}
		const float l_width = l_line.m_endX - l_line.m_x, l_height = l_line.m_endY - l_line.m_y;
		const int l_parts = std::max((int)std::ceil(std::hypot(l_width, l_height) / 0.2f), 1);
		// The first part since the last one that was inside.
		int l_first = 0;
		for (int i = 0; i <= l_parts; i++)
		{
			const float l_middle = (i + 0.5f) / l_parts;
			if (i == l_parts || std::any_of(l_near.begin(), l_near.end(), [&](const Box* p_box) { return l_isInside(*p_box, l_line.m_x + l_middle * l_width, l_line.m_y + l_middle * l_height); }))
			{
				if (i > l_first)
				{
					const float l_start = (float)l_first / l_parts, l_end = (float)i / l_parts;
					l_kept.push_back({ l_line.m_x + l_start * l_width, l_line.m_y + l_start * l_height, l_line.m_x + l_end * l_width, l_line.m_y + l_end * l_height, l_line.m_letter });
				}
				l_first = i + 1;
			}
		}
	}
	return l_kept;
}

// How far the middle of every pixel is from the edges, but never more than REACH. The outlines say what is inside.
static std::vector<float> measure(const std::vector<Line>& p_edges, const std::vector<Line>& p_outlines, int p_width)
{
	std::vector<float> l_squares((size_t)p_width * STRIP_HEIGHT, REACH * REACH);
	std::vector<int> l_crossings(l_squares.size(), 0);
	for (const Line& l_line : p_edges)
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
		}
	}
	for (const Line& l_line : p_outlines)
	{
		const float l_width = l_line.m_endX - l_line.m_x, l_height = l_line.m_endY - l_line.m_y;
		const int l_low = std::max((int)std::floor(std::min(l_line.m_y, l_line.m_endY)) - 1, 0);
		const int l_high = std::min((int)std::ceil(std::max(l_line.m_y, l_line.m_endY)) + 1, STRIP_HEIGHT);
		for (int y = l_low; y < l_high; y++)
		{
			const float l_up = y + 0.5f - l_line.m_y;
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

// How many pixels a unit gets. Long texts get fewer, so that they fit.
static float getPixelScale(float p_length)
{
	const float l_fullScale = stbtt_ScaleForPixelHeight(&getFonts()[0].m_info, STRIP_HEIGHT - 2.0f * PADDING);
	return std::min(l_fullScale, (WIDTH_LIMIT - 2.0f * PADDING) / std::max(p_length, 1.0f));
}

ImVec2 TextAtlas::getReach(const std::string& p_text)
{
	const float l_length = arrange(p_text).m_length;
	const float l_letterSize = CAPITAL_HEIGHT * getPixelScale(l_length);
	return ImVec2(0.5f * l_length / CAPITAL_HEIGHT + PADDING / l_letterSize, 0.5f * STRIP_HEIGHT / l_letterSize);
}

bool TextAtlas::hasLetters(const std::string& p_text)
{
	const std::vector<int> l_characters = getCharacters(p_text);
	return std::all_of(l_characters.begin(), l_characters.end(), [](int p_character) { return p_character == NO_JOINER || p_character == JOINER || findFont(p_character) >= 0; });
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
		const Layout l_layout = arrange(l_text);
		const float l_scale = getPixelScale(l_layout.m_length);
		Place l_place;
		l_place.m_firstRow = (int)l_strips.size() * STRIP_HEIGHT;
		l_place.m_width = std::min((int)std::ceil(l_layout.m_length * l_scale) + 2 * PADDING, WIDTH_LIMIT);
		l_place.m_letterSize = CAPITAL_HEIGHT * l_scale;
		const std::vector<Line> l_outlines = getOutlines(l_layout, l_scale);
		const bool l_isHindi = std::any_of(l_layout.m_letters.begin(), l_layout.m_letters.end(), [](const Letter& p_letter) { return p_letter.m_font == DEVANAGARI; });
		l_strips.push_back(measure(l_isHindi ? removeInside(l_outlines, l_layout) : l_outlines, l_outlines, l_place.m_width));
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
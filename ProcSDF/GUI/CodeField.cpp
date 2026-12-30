#define IMGUI_DEFINE_MATH_OPERATORS
#include "GUI/CodeField.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <unordered_set>
#include "ImGUI/imgui_internal.h"
#include "GUI/ItemFinder.h"
#include "GUI/Theme.h"

static const ImVec2 PADDING(10.0f, 12.0f);
static const ImU32 COMMENT = theme::rgb(0x8A7FB0);
static const int TAB_SIZE = 4;

// WHILE TYPING

// What the callback of the text field works with.
struct Editing
{
	std::string* m_code;
	// How long the code was before the last key.
	int m_length;
};

static int handleTyping(ImGuiInputTextCallbackData* p_data)
{
	Editing& l_editing = *(Editing*)p_data->UserData;
	if (p_data->EventFlag == ImGuiInputTextFlags_CallbackResize)
	{
		l_editing.m_code->resize(p_data->BufTextLen);
		p_data->Buf = &(*l_editing.m_code)[0];
		return 0;
	}
	const int l_cursor = p_data->CursorPos;
	const std::string l_text(p_data->Buf, p_data->BufTextLen);
	// Where this line starts, and whether there is nothing but spaces between that and the cursor.
	const auto l_getStart = [&](int p_end) { return p_end < 1 ? 0 : (int)(l_text.rfind('\n', p_end - 1) + 1); };
	const auto l_isEmpty = [&](int p_start, int p_end) { return l_text.find_first_not_of(' ', p_start) >= (size_t)p_end; };
	if (p_data->BufTextLen == l_editing.m_length - 1 && ImGui::IsKeyPressed(ImGuiKey_Backspace))
	{
		// At the start of a line it takes four spaces at once, because that is what Tab gives.
		const int l_start = l_getStart(l_cursor), l_rest = (l_cursor - l_start) % TAB_SIZE;
		if (l_rest == TAB_SIZE - 1 && l_isEmpty(l_start, l_cursor))
		{
			p_data->DeleteChars(l_cursor - l_rest, l_rest);
		}
		return 0;
	}
	if (p_data->BufTextLen != l_editing.m_length + 1 || l_cursor < 1)
	{
		return 0;
	}
	const char l_typed = l_text[l_cursor - 1];
	if (l_typed == '\t')
	{
		const int l_column = l_cursor - 1 - l_getStart(l_cursor - 1);
		p_data->DeleteChars(l_cursor - 1, 1);
		p_data->InsertChars(l_cursor - 1, std::string(TAB_SIZE - l_column % TAB_SIZE, ' ').c_str());
	}
	else if (l_typed == '\n')
	{
		// A new line starts where the last one did, and one further in behind a bracket.
		const size_t l_start = l_getStart(l_cursor - 1);
		const size_t l_first = std::min(l_text.find_first_not_of(" \t", l_start), (size_t)l_cursor - 1);
		const std::string l_indent = l_text.substr(l_start, l_first - l_start);
		const size_t l_last = l_text.find_last_not_of(" \t\n", l_cursor - 1);
		const bool l_isBlock = l_last != std::string::npos && l_last >= l_start && l_text[l_last] == '{';
		if (l_isBlock && l_text[l_cursor] == '}')
		{
			p_data->InsertChars(l_cursor, ("\n" + l_indent).c_str());
			p_data->CursorPos = l_cursor;
		}
		p_data->InsertChars(l_cursor, (l_indent + std::string(l_isBlock ? TAB_SIZE : 0, ' ')).c_str());
	}
	else if (l_typed == '}')
	{
		// The end of a block goes back out if there is nothing else in its line.
		const int l_start = l_getStart(l_cursor - 1);
		if (l_cursor - 1 - l_start >= TAB_SIZE && l_isEmpty(l_start, l_cursor - 1))
		{
			p_data->DeleteChars(l_cursor - 1 - TAB_SIZE, TAB_SIZE);
		}
	}
	return 0;
}

// COLORS

static bool isPartOfName(char p_character)
{
	return std::isalnum((unsigned char)p_character) || p_character == '_';
}

static ImU32 getColor(const std::string& p_word, bool p_isCalled, const std::vector<std::string>& p_words)
{
	static const std::unordered_set<std::string> s_keywords = { "if", "else", "for", "while", "do", "return", "break", "continue", "switch", "case", "default",
		"discard", "const", "in", "out", "inout", "struct", "uniform", "highp", "mediump", "lowp", "precision" };
	static const std::unordered_set<std::string> s_types = { "void", "float", "int", "uint", "bool", "vec2", "vec3", "vec4", "ivec2", "ivec3", "ivec4", "uvec2",
		"uvec3", "uvec4", "bvec2", "bvec3", "bvec4", "mat2", "mat3", "mat4", "scatter_info" };
	if (std::isdigit((unsigned char)p_word[0]) || p_word[0] == '.' || p_word == "true" || p_word == "false")
	{
		return theme::ORANGE;
	}
	if (s_keywords.count(p_word))
	{
		return theme::PINK;
	}
	if (s_types.count(p_word))
	{
		return theme::TEAL;
	}
	if (std::find(p_words.begin(), p_words.end(), p_word) != p_words.end())
	{
		return theme::GREEN;
	}
	return p_isCalled ? theme::BLUE : theme::TEXT;
}

// Goes through the code and calls p_draw with every piece that has a color of its own, and never with more than a line.
template<typename Draw>
static void splitCode(const std::string& p_code, const std::vector<std::string>& p_words, const Draw& p_draw)
{
	const size_t l_length = p_code.size();
	const auto l_drawLines = [&](size_t p_from, size_t p_to, ImU32 p_color) {
		while (p_from < p_to)
		{
			const size_t l_end = std::min(p_code.find('\n', p_from), p_to);
			p_draw(p_from, l_end, p_color);
			p_from = l_end + 1;
		}
	};
	size_t i = 0;
	while (i < l_length)
	{
		size_t l_end = i + 1;
		if (p_code.compare(i, 2, "//") == 0)
		{
			l_end = std::min(p_code.find('\n', i), l_length);
			l_drawLines(i, l_end, COMMENT);
		}
		else if (p_code.compare(i, 2, "/*") == 0)
		{
			const size_t l_close = p_code.find("*/", i + 2);
			l_end = l_close == std::string::npos ? l_length : l_close + 2;
			l_drawLines(i, l_end, COMMENT);
		}
		else if (p_code[i] == '#')
		{
			while (l_end < l_length && isPartOfName(p_code[l_end]))
			{
				l_end++;
			}
			p_draw(i, l_end, theme::PURPLE);
		}
		else if (isPartOfName(p_code[i]) || (p_code[i] == '.' && l_end < l_length && std::isdigit((unsigned char)p_code[l_end])))
		{
			const bool l_isNumber = !std::isalpha((unsigned char)p_code[i]) && p_code[i] != '_';
			while (l_end < l_length && (isPartOfName(p_code[l_end]) || (l_isNumber && p_code[l_end] == '.')))
			{
				l_end++;
			}
			const size_t l_next = p_code.find_first_not_of(" \t", l_end);
			p_draw(i, l_end, getColor(p_code.substr(i, l_end - i), l_next != std::string::npos && p_code[l_next] == '(', p_words));
		}
		else if (!std::isspace((unsigned char)p_code[i]))
		{
			p_draw(i, l_end, theme::QUIET);
		}
		i = l_end;
	}
}

// DRAWING

bool CodeField::draw(const std::string& p_label, std::string& p_code, const ImVec2& p_size, const std::vector<std::string>& p_words, int p_markedLine, bool p_mustFocus)
{
	theme::pushFont(theme::Font::CODE);
	const ImFont* l_font = ImGui::GetFont();
	const float l_lineHeight = ImGui::GetFontSize();
	const int l_lines = 1 + (int)std::count(p_code.begin(), p_code.end(), '\n');
	const float l_gutter = ImGui::CalcTextSize(l_lines > 99 ? "0000" : "000").x + PADDING.x;
	const ImVec2 l_corner = ImGui::GetCursorScreenPos(), l_end = l_corner + p_size;
	ImDrawList* l_below = ImGui::GetWindowDrawList();
	l_below->AddRectFilled(l_corner, l_end, ImGui::GetColorU32(theme::CANVAS), theme::FIELD_ROUNDING);

	// The text field of ImGui does all the work, but its text is invisible, because it can only have one color.
	ImGui::SetCursorScreenPos(l_corner + ImVec2(l_gutter, 0.0f));
	ImGui::PushStyleColor(ImGuiCol_Text, 0);
	ImGui::PushStyleColor(ImGuiCol_FrameBg, 0);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, PADDING);
	const std::string l_label = "##" + p_label;
	const ImGuiID l_ID = ImGui::GetID(l_label.c_str());
	if (p_mustFocus)
	{
		ImGui::SetKeyboardFocusHere();
	}
	Editing l_editing = { &p_code, (int)p_code.size() };
	const bool l_hasChanged = ImGui::InputTextMultiline(l_label.c_str(), &p_code[0], p_code.size() + 1, p_size - ImVec2(l_gutter, 0.0f),
		ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_CallbackAlways, handleTyping, &l_editing);
	ImGui::PopStyleVar();
	ImGui::PopStyleColor(2);
	ItemFinder::add(p_label, l_corner, l_end);

	ImGuiContext& l_context = *ImGui::GetCurrentContext();
	ImGuiWindow* l_field = ImGui::GetCurrentWindow()->DC.ChildWindows.empty() ? nullptr : ImGui::GetCurrentWindow()->DC.ChildWindows.back();
	if (!l_field || l_field->ChildId != l_ID)
	{
		theme::popFont();
		return l_hasChanged;
	}
	ImGuiInputTextState* l_state = ImGui::GetInputTextState(l_ID);
	const bool l_isActive = l_context.ActiveId == l_ID;
	const bool l_isScrolled = l_state && (l_isActive || l_context.ActiveId == ImGui::GetWindowScrollbarID(l_field, ImGuiAxis_Y));
	if (l_isActive)
	{
		// Escape brings back this text. Nobody wants to lose what they wrote, so it is always the current one.
		l_state->InitialTextA.resize((int)p_code.size() + 1);
		memcpy(l_state->InitialTextA.Data, p_code.c_str(), p_code.size() + 1);
	}
	const ImVec2 l_start(l_field->Pos.x + PADDING.x - (l_isScrolled ? l_state->ScrollX : 0.0f), l_field->Pos.y + PADDING.y - l_field->Scroll.y);
	const auto l_getTop = [&](int p_line) { return std::floor(l_start.y + p_line * l_lineHeight); };
	const auto l_isVisible = [&](int p_line) { return l_getTop(p_line + 1) > l_corner.y && l_getTop(p_line) < l_end.y; };

	int l_cursorLine = -1;
	float l_cursorX = 0.0f;
	if (l_isActive)
	{
		const ImWchar* l_text = l_state->TextW.Data;
		const int l_cursor = l_state->Stb.cursor;
		l_cursorLine = (int)std::count(l_text, l_text + l_cursor, (ImWchar)'\n');
		for (int i = l_cursor - 1; i >= 0 && l_text[i] != '\n'; i--)
		{
			l_cursorX += l_font->GetCharAdvance(l_text[i]) * l_lineHeight / l_font->FontSize;
		}
	}

	// The numbers of the lines are next to the field.
	l_below->PushClipRect(l_corner, l_end, true);
	for (int i = 0; i < l_lines; i++)
	{
		if (l_isVisible(i))
		{
			const std::string l_number = std::to_string(i + 1);
			const bool l_isMarked = i + 1 == p_markedLine;
			const float l_width = ImGui::CalcTextSize(l_number.c_str()).x;
			l_below->AddText(ImVec2(l_corner.x + l_gutter - l_width - 2.0f, l_getTop(i)),
				ImGui::GetColorU32(l_isMarked ? theme::RED : i == l_cursorLine ? theme::QUIET : theme::fade(COMMENT, 0.6f)), l_number.c_str());
		}
	}
	l_below->PopClipRect();

	ImDrawList* l_drawList = l_field->DrawList;
	const float l_right = l_field->Pos.x + l_field->Size.x - (l_field->ScrollbarY ? l_field->ScrollbarSizes.x : 0.0f);
	l_drawList->PushClipRect(l_field->Pos, ImVec2(l_right, l_end.y), false);
	if (p_markedLine > 0)
	{
		l_drawList->AddRectFilled(ImVec2(l_field->Pos.x + 4.0f, l_getTop(p_markedLine - 1)), ImVec2(l_right - 4.0f, l_getTop(p_markedLine)), ImGui::GetColorU32(theme::fade(theme::RED, 0.2f)), 4.0f);
	}
	// Where the piece that comes next starts.
	int l_line = 0;
	size_t l_place = 0;
	float l_x = 0.0f;
	const auto l_measure = [&](size_t p_from, size_t p_to) {
		return l_font->CalcTextSizeA(l_lineHeight, FLT_MAX, 0.0f, p_code.c_str() + p_from, p_code.c_str() + p_to).x;
	};
	splitCode(p_code, p_words, [&](size_t p_from, size_t p_to, ImU32 p_color) {
		while (true)
		{
			const size_t l_break = p_code.find('\n', l_place);
			if (l_break == std::string::npos || l_break >= p_from)
			{
				break;
			}
			l_place = l_break + 1;
			l_x = 0.0f;
			l_line++;
		}
		l_x += l_measure(l_place, p_from);
		if (l_isVisible(l_line))
		{
			l_drawList->AddText(l_font, l_lineHeight, ImVec2(l_start.x + l_x, l_getTop(l_line)), ImGui::GetColorU32(p_color), p_code.c_str() + p_from, p_code.c_str() + p_to);
		}
		l_x += l_measure(p_from, p_to);
		l_place = p_to;
	});
	if (l_isActive && std::fmod(std::max(l_state->CursorAnim, 0.0f), 1.2f) <= 0.8f)
	{
		const ImVec2 l_top(std::floor(l_start.x + l_cursorX), l_getTop(l_cursorLine));
		l_drawList->AddRectFilled(l_top, l_top + ImVec2(2.0f, l_lineHeight - 1.0f), ImGui::GetColorU32(theme::PINK));
	}
	l_drawList->PopClipRect();
	theme::popFont();
	return l_hasChanged;
}

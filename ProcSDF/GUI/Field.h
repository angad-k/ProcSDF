#pragma once
#include <string>
#include "ImGUI/imgui.h"
#include "Common/parameter.h"
#include "GUI/Theme.h"

// What people change values with. The label is inside of the field, so that there is a lot to grab.
// Like in Theme.h, what comes after ## in a label isn't shown, but tests can find it.
namespace field
{
	// How a number looks and how it reacts to the mouse.
	struct Format
	{
		// How much it changes per pixel.
		float m_speed = 0.01f;
		// There are no limits when these are the same.
		float m_min = 0.0f;
		float m_max = 0.0f;
		// Comes right after the number, for instance a degree sign.
		std::string m_unit;
		// Whole numbers also have buttons for one less and one more.
		bool m_isWhole = false;
		// Numbers with sensible limits are sliders, but a narrow field has no room for that.
		bool m_canSlide = true;
	};
	Format getFormat(const Parameter& p_parameter);
	// The number with no more digits than people need, like 0.35 or 12.
	std::string toText(float p_value, const Format& p_format = Format());

	struct Options
	{
		// 0 fills the line, and a negative one fills it except for that much.
		float m_width = 0.0f;
		ImU32 m_labelColor = theme::QUIET;
		// Appears when the mouse rests on the label.
		std::string m_description;
		// What an arrow brings back, for instance "2". Leave it empty while there is nothing to bring back.
		std::string m_original;
		// For a color that moves by itself: how far it is on its way, from 0 to 1.
		bool m_isMoving = false;
		float m_progress = 0.0f;
	};

	enum class Event
	{
		NONE,
		CHANGED,
		RESET, // someone wants the original back
		CLICKED // only for labels and for what moves by itself. Otherwise a click lets people type or pick.
	};

	// Drag it sideways, slower with Shift, or click it to type. With sensible limits it is also a slider.
	Event number(const std::string& p_label, float& p_value, const Format& p_format = Format(), const Options& p_options = Options());
	// The same for a number that may move by itself. It shows what the number is right now, and dragging it takes both
	// ends of the motion along.
	Event number(const std::string& p_label, Number& p_number, const Format& p_format = Format(), const Options& p_options = Options());
	// Red, green and blue from 0 to 1. A click opens a palette.
	Event color(const std::string& p_label, float* p_color, const Options& p_options = Options());
	// Only the label, for instance above the fields of a vector.
	Event label(const std::string& p_label, float p_height = theme::ROW_SIZE, const Options& p_options = Options());
	// Whether someone is changing the last field right now, with the mouse, the keyboard or the palette.
	bool isInUse();
	// Whether a number is being dragged. Escape brings back what it was, and shouldn't do anything else then.
	bool isDragging();
}

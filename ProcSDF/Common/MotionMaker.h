#pragma once
#include <vector>
#include "Common/parameter.h"

// Finds motions that look good right away, whatever a parameter is and whatever it is set to.
// The index is which number of a vector it is about. Everything else only has 0.
namespace MotionMaker
{
	// What people choose from. Some of these move more than one number.
	enum class Choice
	{
		NONE,
		SWING,
		SPIN, // for angles
		FLOW, // one way for everything else
		CIRCLE, // two axes that swing one after the other
		RAINBOW, // red, green and blue that swing one after the other
		BOUNCE,
		DRIFT, // a place floats around along all of its axes
		PULSE,
		MUSIC // everything can do this, so it isn't one of getChoices
	};

	// Switches and whole numbers stay where they are.
	bool canMove(const Parameter& p_parameter);
	// The defaults tell a size from a place.
	std::vector<Choice> getChoices(const Parameter& p_parameter, const Parameter* p_default);
	Choice getFirstChoice(const Parameter& p_parameter);
	// The axis where a choice looks best. A ball bounces up and down, for instance.
	int getBestIndex(const Parameter& p_parameter, const Parameter* p_default, Choice p_choice);

	// What a number does right now.
	Choice getChoice(const Parameter& p_parameter, int p_index);
	// The numbers that move together, starting with this one.
	std::vector<int> getGroup(const Parameter& p_parameter, int p_index);
	// Replaces what the number and its group did before. When someone chose the axis, a place only drifts along that one.
	void start(Parameter& p_parameter, const Parameter* p_default, int p_index, Choice p_choice, bool p_isAxisChosen = false);
	// The whole group goes back to what it was before, or to the closer end if that is somewhere else by now.
	void stop(Parameter& p_parameter, int p_index);
}

#pragma once
#include <string>
#include <vector>

// How a number moves by itself. It repeats a whole number of times per loop, so that a loop never jumps.
struct Motion
{
	enum class Kind
	{
		NONE,
		SWING, // back and forth
		SPIN, // one way, and then it starts over
		BOUNCE, // like a ball on the ground
		DRIFT, // wanders around
		PULSE, // like a heart: a quick beat, and then slowly back
		// The parts of the music that a number can follow. See Music.
		BASS,
		MIDDLE,
		TREBLE,
		COUNT
	};

	Kind m_kind = Kind::NONE;
	float m_from = 0.0f;
	float m_to = 1.0f;
	// How often it repeats per loop.
	int m_repeats = 1;
	// How far ahead it is, as a part of one repeat.
	float m_offset = 0.0f;

	bool isMusic() const
	{
		return m_kind == Kind::BASS || m_kind == Kind::MIDDLE || m_kind == Kind::TREBLE;
	}
	// Which part of the music it follows: 0 for the bass, 1 for the middle and 2 for the treble.
	int getBand() const
	{
		return (int)m_kind - (int)Kind::BASS;
	}

	// How far it is on the way from m_from to m_to at a moment of the loop. Both go from 0 to 1. For music this is what the
	// demo beat does.
	float getProgress(float p_moment) const;
	// The same for right now, whatever the music is.
	float getProgress() const;
	float getValue(float p_moment) const
	{
		return m_from + (m_to - m_from) * getProgress(p_moment);
	}
	float getValue() const
	{
		return m_from + (m_to - m_from) * getProgress();
	}
	// The moment closest to another one where it is this far on its way.
	float findMoment(float p_progress, float p_closeTo) const;

	// What the kinds are called in files.
	static const char* getName(Kind p_kind);
	// NONE when there is no kind with this name.
	static Kind findKind(const std::string& p_name);
};

// A number that people can change and that can move by itself.
struct Number
{
	// What it is while it doesn't move.
	float m_value = 0.0f;
	Motion m_motion;

	Number(float p_value = 0.0f) : m_value(p_value) {}

	bool isMoving() const
	{
		return m_motion.m_kind != Motion::Kind::NONE;
	}
	// What it is right now.
	float get() const;
};

// A value that the generated shader reads.
struct Uniform
{
	std::string m_name;
	int m_size = 1; // how many of the values are used
	float m_values[3] = { 0.0f, 0.0f, 0.0f };

	Uniform(const std::string& p_name, float p_x) : m_name(p_name), m_size(1), m_values{ p_x, 0.0f, 0.0f } {}
	Uniform(const std::string& p_name, float p_x, float p_y) : m_name(p_name), m_size(2), m_values{ p_x, p_y, 0.0f } {}
	Uniform(const std::string& p_name, float p_x, float p_y, float p_z) : m_name(p_name), m_size(3), m_values{ p_x, p_y, p_z } {}
};

// Something that people can change about a node, a material or the scene.
struct Parameter
{
	enum class Type
	{
		NUMBER,
		WHOLE, // a number without decimals
		SWITCH, // 0 or 1
		ANGLE, // in degrees. The shader gets the cosine and sine.
		VECTOR, // x, y and z
		COLOR // red, green and blue. When it moves, all three do.
	};

	// Names it in files and in the shader, so it has to stay the same.
	std::string m_key;
	// What people read.
	std::string m_label;
	Type m_type = Type::NUMBER;
	// Three for a vector or a color, otherwise one.
	std::vector<Number> m_numbers;
	// How much it changes when someone drags it by one pixel.
	float m_speed = 0.01f;
	// How far someone can drag it. There are no limits when these are the same. Files can have other values.
	float m_min = 0.0f;
	float m_max = 0.0f;
	std::string m_description;

	static Parameter number(const std::string& p_key, const std::string& p_label, float p_value, float p_min = 0.0f, float p_max = 0.0f, float p_speed = 0.01f);
	static Parameter whole(const std::string& p_key, const std::string& p_label, int p_value, int p_min, int p_max);
	static Parameter toggle(const std::string& p_key, const std::string& p_label, bool p_value);
	static Parameter angle(const std::string& p_key, const std::string& p_label, float p_degrees);
	static Parameter vector(const std::string& p_key, const std::string& p_label, float p_x, float p_y, float p_z);
	static Parameter color(const std::string& p_key, const std::string& p_label, float p_red, float p_green, float p_blue);
	// Adds an explanation, for the end of one of the above.
	Parameter describe(const std::string& p_description) const;

	bool hasLimits() const
	{
		return m_min != m_max;
	}
	bool isMoving() const;
	// Whether it is the same as another one with this key, motion included.
	bool hasSameValue(const Parameter& p_other) const;
	// What it is right now, for the shader.
	Uniform getUniform(const std::string& p_name) const;
};

// nullptr when there is none with this key.
Parameter* findParameter(std::vector<Parameter>& p_parameters, const std::string& p_key);
// For when something gets other parameters: the new ones, with what people have changed about the old ones.
std::vector<Parameter> takeOverValues(const std::vector<Parameter>& p_new, const std::vector<Parameter>& p_old, const std::vector<Parameter>& p_oldDefaults);

#include "Common/ShareLink.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <json/json.h>
#include <LodePNG/lodepng.h>
#include "Common/ShareLinkPrimer.h"

// The character in front says how the rest is packed. '1' is the text of the project, compressed with zlib. '2' walks through
// the project and guesses every value from the ones before it, so that only what is new takes space.
//
// People keep links, so they have to open forever. Nothing in this file or in ShareLinkPrimer.h that changes a guess can
// change anymore: no context, no number, no order. A better way to pack needs a new character, next to these two. New
// kinds of nodes, settings and values are fine, because everything that the primer doesn't know gets spelled out.
static const char ZLIB_FORMAT = '1';
static const char GUESSING_FORMAT = '2';
static const char* const CHARACTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

// Much more than any scene needs. Without these, a tiny link could fill up the memory or take forever.
static const size_t SIZE_LIMIT = 16 * 1024 * 1024;
static const int ATOM_LIMIT = 200000;
static const size_t NEW_TEXT_LIMIT = 300000;
static const size_t TEXT_LIMIT = 4 * 1024 * 1024;
static const int DEPTH_LIMIT = 16;
static const Json::ArrayIndex ITEM_LIMIT = 2000;

static std::string toCharacters(const std::string& p_bytes)
{
	std::string l_characters;
	unsigned l_bits = 0;
	int l_bitCount = 0;
	for (const char l_byte : p_bytes)
	{
		l_bits = (l_bits << 8) | (unsigned char)l_byte;
		l_bitCount += 8;
		while (l_bitCount >= 6)
		{
			l_bitCount -= 6;
			l_characters += CHARACTERS[(l_bits >> l_bitCount) & 63];
		}
	}
	if (l_bitCount > 0)
	{
		l_characters += CHARACTERS[(l_bits << (6 - l_bitCount)) & 63];
	}
	return l_characters;
}

// Returns false if there is anything in it that toCharacters doesn't make. Skips the format in front.
static bool toBytes(const std::string& p_packed, std::string& p_bytes)
{
	const std::string l_characters = CHARACTERS;
	unsigned l_bits = 0;
	int l_bitCount = 0;
	for (size_t i = 1; i < p_packed.size(); i++)
	{
		const size_t l_value = l_characters.find(p_packed[i]);
		if (l_value == std::string::npos)
		{
			return false;
		}
		l_bits = (l_bits << 6) | (unsigned)l_value;
		l_bitCount += 6;
		if (l_bitCount >= 8)
		{
			l_bitCount -= 8;
			p_bytes += (char)((l_bits >> l_bitCount) & 255);
		}
	}
	return true;
}

// GUESSING

static uint32_t hash()
{
	return 0x9E3779B9u;
}

// Of a few numbers in a row.
template <typename... Rest>
static uint32_t hashOnto(uint32_t p_hash, uint32_t p_value, Rest... p_rest)
{
	p_hash = (p_hash ^ p_value) * 0x2C1B3C6Du;
	p_hash ^= p_hash >> 15;
	p_hash *= 0x297A2D39u;
	p_hash ^= p_hash >> 13;
	if constexpr (sizeof...(p_rest) > 0)
	{
		return hashOnto(p_hash, (uint32_t)p_rest...);
	}
	else
	{
		return p_hash;
	}
}

template <typename... Values>
static uint32_t hash(uint32_t p_first, Values... p_values)
{
	return hashOnto(hash(), p_first, (uint32_t)p_values...);
}

static uint32_t hashText(const std::string& p_text)
{
	uint32_t l_hash = 7;
	for (const char l_byte : p_text)
	{
		l_hash = hash(l_hash, (unsigned char)l_byte);
	}
	return l_hash;
}

// Turns yes or no questions into bytes and back. The better the chances that it gets, the fewer bytes there are.
class BitCoder
{
private:
	const std::string* m_input;
	size_t m_position = 0;
	std::string m_output;
	// The answers so far narrow down where in this range the bytes are, seen as a number.
	uint32_t m_low = 0;
	uint32_t m_high = 0xFFFFFFFFu;
	uint32_t m_value = 0;
	bool m_isMuted = false;

	unsigned readByte()
	{
		// The last bytes are left out when they are 0, but there are never more than 4 of them.
		if (m_position >= m_input->size() + 4)
		{
			throw std::runtime_error("the end is missing");
		}
		const unsigned l_byte = m_position < m_input->size() ? (unsigned char)(*m_input)[m_position] : 0;
		m_position++;
		return l_byte;
	}
public:
	// Writes if there is no input.
	explicit BitCoder(const std::string* p_input) : m_input(p_input)
	{
		for (int i = 0; i < 4 && m_input; i++)
		{
			m_value = (m_value << 8) | readByte();
		}
	}

	bool isReading() const
	{
		return m_input && !m_isMuted;
	}

	// For learning: nothing gets read or written.
	void setMuted(bool p_isMuted)
	{
		m_isMuted = p_isMuted;
	}

	// The chance for yes is between 1 and 4095 of 4096. Returns the answer, which is p_bit unless this is reading.
	bool code(bool p_bit, int p_chance)
	{
		if (m_isMuted)
		{
			return p_bit;
		}
		const uint32_t l_middle = m_low + ((m_high - m_low) >> 12) * (uint32_t)p_chance;
		const bool l_bit = m_input ? m_value <= l_middle : p_bit;
		(l_bit ? m_high : m_low) = l_bit ? l_middle : l_middle + 1;
		while (((m_low ^ m_high) & 0xFF000000u) == 0)
		{
			if (m_input)
			{
				m_value = (m_value << 8) | readByte();
			}
			else
			{
				m_output += (char)(m_high >> 24);
			}
			m_low <<= 8;
			m_high = (m_high << 8) | 255;
		}
		return l_bit;
	}

	std::string finish()
	{
		// As few bytes as it takes to end up in the range, with only zeros after them.
		for (int l_count = 0; l_count <= 4; l_count++)
		{
			const uint64_t l_step = 1ull << (32 - 8 * l_count);
			const uint64_t l_value = (m_low + l_step - 1) / l_step * l_step;
			if (l_value <= m_high)
			{
				for (int i = 0; i < l_count; i++)
				{
					m_output += (char)((l_value >> (24 - 8 * i)) & 255);
				}
				break;
			}
		}
		return m_output;
	}
};

// Learns how likely the answers to questions are. For each question there are several contexts, which are hashes of what is
// known. It remembers the answers in every context, and learns how much each of them is worth.
// All of it is done with whole numbers, so that every computer comes to the same result.
class Guesser
{
public:
	enum Kind { NEW, SAME, TYPE, SIGN, LENGTH, WHOLE, FAR_WHOLE, DIGIT, IS_BYTE, BYTE, TEXT, KIND_COUNT };
private:
	static constexpr int MAX_CONTEXTS = 8;
	static constexpr int LEVELS = 11;
	static constexpr uint32_t SLOT_COUNT = 1u << 20;
	static constexpr int START_WEIGHT = 23593;
	static constexpr int MAX_WEIGHT = 1 << 20;

	// How often the answer was no and yes.
	struct Slot
	{
		uint16_t m_check = 0;
		uint8_t m_counts[2] = { 0, 0 };
	};
	// The chance for yes after so many times no and yes, of 65536.
	struct Chance
	{
		int m_chance;
		int m_count;
	};

	std::vector<Slot> m_slots = std::vector<Slot>(SLOT_COUNT);
	std::vector<std::array<Chance, LEVELS * LEVELS>> m_chances;
	int m_weights[KIND_COUNT][MAX_CONTEXTS + 1][MAX_CONTEXTS];
	std::array<int, 4096> m_stretched;
	std::array<uint8_t, 256> m_levels;

	// From the logarithm of the odds to a chance, and m_stretched is the way back.
	static int squash(int p_value)
	{
		static const int s_curve[33] = { 1, 2, 3, 6, 10, 16, 27, 45, 73, 120, 194, 310, 488, 747, 1101, 1546, 2047, 2549, 2994, 3348, 3607, 3785, 3901, 3975,
			4022, 4050, 4068, 4079, 4085, 4089, 4092, 4093, 4094 };
		if (p_value > 2047)
		{
			return 4095;
		}
		if (p_value < -2047)
		{
			return 1;
		}
		const int l_part = p_value & 127, l_index = (p_value >> 7) + 16;
		return (s_curve[l_index] * (128 - l_part) + s_curve[std::min(l_index + 1, 32)] * l_part + 64) >> 7;
	}
public:
	Guesser() : m_chances((size_t)KIND_COUNT * MAX_CONTEXTS)
	{
		static const int s_starts[LEVELS] = { 0, 1, 2, 3, 4, 5, 7, 10, 15, 23, 36 };
		for (int i = 0; i < 256; i++)
		{
			m_levels[i] = (uint8_t)(std::upper_bound(s_starts, s_starts + LEVELS, i) - s_starts - 1);
		}
		for (auto& l_chances : m_chances)
		{
			for (int l_no = 0; l_no < LEVELS; l_no++)
			{
				for (int l_yes = 0; l_yes < LEVELS; l_yes++)
				{
					l_chances[l_no * LEVELS + l_yes] = { 65535 * (5 * s_starts[l_yes] + 2) / (5 * (s_starts[l_no] + s_starts[l_yes]) + 4), 0 };
				}
			}
		}
		std::fill_n(&m_weights[0][0][0], KIND_COUNT * (MAX_CONTEXTS + 1) * MAX_CONTEXTS, START_WEIGHT);
		int l_next = 0;
		for (int i = -2047; i <= 2047; i++)
		{
			for (const int l_end = squash(i); l_next <= l_end; l_next++)
			{
				m_stretched[l_next] = i;
			}
		}
		std::fill(m_stretched.begin() + l_next, m_stretched.end(), 2047);
	}

	bool code(BitCoder& p_coder, Kind p_kind, const uint32_t* p_contexts, int p_contextCount, bool p_bit)
	{
		uint32_t l_places[MAX_CONTEXTS];
		int l_states[MAX_CONTEXTS], l_inputs[MAX_CONTEXTS], l_known = 0;
		for (int i = 0; i < p_contextCount; i++)
		{
			const uint32_t l_hash = hash((uint32_t)p_kind * 32 + i, p_contexts[i]);
			l_places[i] = l_hash % SLOT_COUNT;
			Slot& l_slot = m_slots[l_places[i]];
			const uint16_t l_check = (uint16_t)(l_hash >> 20);
			if (l_slot.m_check != l_check)
			{
				l_slot = Slot();
				l_slot.m_check = l_check;
			}
			l_states[i] = m_levels[l_slot.m_counts[0]] * LEVELS + m_levels[l_slot.m_counts[1]];
			l_inputs[i] = l_states[i] ? m_stretched[m_chances[p_kind * MAX_CONTEXTS + i][l_states[i]].m_chance >> 4] : 0;
			l_known += l_states[i] != 0;
		}
		int* l_weights = m_weights[p_kind][l_known];
		int64_t l_sum = 0;
		for (int i = 0; i < p_contextCount; i++)
		{
			l_sum += (int64_t)l_inputs[i] * l_weights[i];
		}
		const int l_chance = squash((int)std::min<int64_t>(std::max<int64_t>(l_sum >> 16, -2048), 2048));
		const bool l_bit = p_coder.code(p_bit, l_chance);

		const int l_error = ((l_bit ? 4096 : 0) - l_chance) * 14;
		for (int i = 0; i < p_contextCount; i++)
		{
			l_weights[i] = std::min(std::max(l_weights[i] + ((l_inputs[i] * l_error + 0x8000) >> 16), -MAX_WEIGHT), MAX_WEIGHT);
			if (l_states[i])
			{
				Chance& l_learned = m_chances[p_kind * MAX_CONTEXTS + i][l_states[i]];
				l_learned.m_chance += 2 * ((l_bit ? 65535 : 0) - l_learned.m_chance) / (2 * l_learned.m_count + 15);
				l_learned.m_count = std::min(l_learned.m_count + 1, 96);
			}
			uint8_t& l_same = m_slots[l_places[i]].m_counts[l_bit];
			uint8_t& l_other = m_slots[l_places[i]].m_counts[!l_bit];
			l_same = (uint8_t)std::min(l_same + 1, 60);
			// What happened long ago counts less.
			l_other = l_other > 3 ? (uint8_t)((l_other + 3) >> 1) : l_other;
		}
		return l_bit;
	}
};

// ATOMS

// What a project consists of: numbers, texts, and the beginnings of lists and objects. The names in objects are atoms too.
struct Atom
{
	enum Type { NOTHING, NO, YES, WHOLE, REAL, TEXT, LIST, OBJECT };

	Type m_type = NOTHING;
	bool m_isNegative = false;
	// The digits of a number without zeros at its sides, or the text. Lists have their length here.
	std::string m_text;
	// How many of the digits are in front of the point. Below 0 there are zeros behind it.
	int m_whole = 0;
	uint32_t m_hash = 0;

	bool isNumber() const
	{
		return m_type == WHOLE || m_type == REAL;
	}

	bool operator==(const Atom& p_other) const
	{
		return m_hash == p_other.m_hash && m_type == p_other.m_type && m_isNegative == p_other.m_isNegative && m_whole == p_other.m_whole && m_text == p_other.m_text;
	}

	Atom& finish()
	{
		m_hash = hash(hashText(m_text), m_type, m_isNegative, m_whole);
		return *this;
	}
};

static Atom makeAtom(Atom::Type p_type, const std::string& p_text = "", bool p_isNegative = false, int p_whole = 0)
{
	Atom l_atom;
	l_atom.m_type = p_type;
	l_atom.m_text = p_text;
	l_atom.m_isNegative = p_isNegative;
	l_atom.m_whole = p_whole;
	return l_atom.finish();
}

static Atom makeWhole(int64_t p_value, Atom::Type p_type = Atom::WHOLE)
{
	const std::string l_digits = p_value ? std::to_string(std::abs(p_value)) : "";
	return makeAtom(p_type, l_digits, p_value < 0, (int)l_digits.size());
}

static Atom makeReal(double p_value)
{
	if (!std::isfinite(p_value))
	{
		throw std::runtime_error("a number is endless");
	}
	if (p_value == 0.0)
	{
		return makeAtom(Atom::REAL, "", std::signbit(p_value));
	}
	// Seven digits, like in projects.
	char l_text[32];
	std::snprintf(l_text, sizeof(l_text), "%.6e", std::fabs(p_value));
	const std::string l_written = l_text;
	const size_t l_exponent = l_written.find('e');
	std::string l_digits;
	std::copy_if(l_written.begin(), l_written.begin() + l_exponent, std::back_inserter(l_digits), [](char p_character) { return p_character >= '0' && p_character <= '9'; });
	l_digits.erase(l_digits.find_last_not_of('0') + 1);
	return makeAtom(Atom::REAL, l_digits, p_value < 0.0, std::atoi(l_written.c_str() + l_exponent + 1) + 1);
}

static Atom toAtom(const Json::Value& p_value)
{
	switch (p_value.type())
	{
	case Json::nullValue:
		return makeAtom(Atom::NOTHING);
	case Json::booleanValue:
		return makeAtom(p_value.asBool() ? Atom::YES : Atom::NO);
	case Json::intValue:
	case Json::uintValue:
		if (!p_value.isInt64())
		{
			throw std::runtime_error("a number is too big");
		}
		return makeWhole(p_value.asInt64());
	case Json::realValue:
		return makeReal(p_value.asDouble());
	case Json::stringValue:
		return makeAtom(Atom::TEXT, p_value.asString());
	case Json::arrayValue:
		return makeWhole(p_value.size(), Atom::LIST);
	case Json::objectValue:
		return makeAtom(Atom::OBJECT);
	}
	return Atom();
}

static int64_t toWhole(const Atom& p_atom)
{
	const int64_t l_value = p_atom.m_text.empty() ? 0 : std::strtoll(p_atom.m_text.c_str(), nullptr, 10);
	return p_atom.m_isNegative ? -l_value : l_value;
}

static Json::Value toJson(const Atom& p_atom)
{
	switch (p_atom.m_type)
	{
	case Atom::NO:
	case Atom::YES:
		return p_atom.m_type == Atom::YES;
	case Atom::WHOLE:
		return (Json::Int64)toWhole(p_atom);
	case Atom::REAL:
	{
		// Without a point, because that is a comma in some countries.
		const double l_value = p_atom.m_text.empty() ? 0.0 : std::strtod((p_atom.m_text + "e" + std::to_string(p_atom.m_whole - (int)p_atom.m_text.size())).c_str(), nullptr);
		return p_atom.m_isNegative ? -l_value : l_value;
	}
	case Atom::TEXT:
		return p_atom.m_text;
	case Atom::LIST:
		return Json::Value(Json::arrayValue);
	case Atom::OBJECT:
		return Json::Value(Json::objectValue);
	default:
		return Json::Value();
	}
}

// These return NOTHING when there is no such number, which is never a guess for a number.
static Atom negate(const Atom& p_number)
{
	return p_number.isNumber() && !p_number.m_text.empty() ? makeAtom(p_number.m_type, p_number.m_text, !p_number.m_isNegative, p_number.m_whole) : Atom();
}

static Atom getMiddle(const Atom& p_first, const Atom& p_second)
{
	if (p_first.m_type != Atom::REAL || p_second.m_type != Atom::REAL)
	{
		return Atom();
	}
	const int l_decimals[2] = { (int)p_first.m_text.size() - p_first.m_whole, (int)p_second.m_text.size() - p_second.m_whole };
	const int l_most = std::max(l_decimals[0], l_decimals[1]);
	int64_t l_sum = 0;
	for (int i = 0; i < 2; i++)
	{
		int64_t l_number = toWhole(i ? p_second : p_first);
		if (l_number && l_most - l_decimals[i] > 8)
		{
			return Atom();
		}
		for (int j = l_decimals[i]; j < l_most && l_number; j++)
		{
			l_number *= 10;
		}
		l_sum += l_number;
	}
	if (l_sum == 0)
	{
		return makeAtom(Atom::REAL);
	}
	std::string l_digits = std::to_string(std::abs(l_sum) * 5);
	const int l_whole = (int)l_digits.size() - l_most - 1;
	l_digits.erase(l_digits.find_last_not_of('0') + 1);
	return makeAtom(Atom::REAL, l_digits, l_sum < 0, l_whole);
}

// PROJECTS

// Goes through a project and codes every atom of it. It is the same code for both directions, so they always fit together:
// what gets passed in only matters for writing, and what comes back is what was written.
class ProjectCoder
{
private:
	// Atoms that came in a context before, the last one first.
	struct Memory
	{
		std::vector<Atom> m_atoms;
		uint32_t m_last = 0;
	};
	struct NumberStyle
	{
		bool m_isNegative = false;
		int m_length = 0;
		int m_whole = 0;
	};
	struct Candidate
	{
		Atom m_atom;
		uint32_t m_sources;
		uint32_t m_firstSource;
	};
	static constexpr size_t MEMORY_SIZE = 16;
	// Longer lists are lists of things, and not a position or a color.
	static constexpr size_t SHORT_LIST = 4;
	static constexpr uint32_t FROM_MEMORY = 22;
	static constexpr uint32_t FROM_SIMILAR = 28;

	BitCoder m_coder;
	Guesser m_guesser;
	std::unordered_map<uint32_t, Memory> m_memories;
	std::unordered_map<uint32_t, NumberStyle> m_styles;
	std::unordered_map<uint32_t, std::vector<Atom>> m_lastLists;
	// The short list before this one in the same object.
	std::vector<Atom> m_neighbor;
	// Which of the last atoms were new, and how many digits the last new number had.
	uint32_t m_news = 0;
	uint32_t m_lastLength = 0;
	int m_atomCount = 0;
	size_t m_newTextSize = 0;
	size_t m_textSize = 0;
	uint32_t m_check = 0;

	template <size_t COUNT>
	bool ask(Guesser::Kind p_kind, const std::array<uint32_t, COUNT>& p_contexts, bool p_bit)
	{
		return m_guesser.code(m_coder, p_kind, p_contexts.data(), (int)COUNT, p_bit);
	}

	// A number from 0 that takes so many bits.
	template <size_t COUNT>
	int askNumber(Guesser::Kind p_kind, const std::array<uint32_t, COUNT>& p_contexts, int p_value, int p_bits)
	{
		uint32_t l_partial = 1;
		for (int i = p_bits - 1; i >= 0; i--)
		{
			std::array<uint32_t, COUNT> l_contexts;
			std::transform(p_contexts.begin(), p_contexts.end(), l_contexts.begin(), [&](uint32_t p_context) { return hash(p_context, l_partial); });
			l_partial = l_partial * 2 + ask(p_kind, l_contexts, (p_value >> i) & 1);
		}
		return (int)l_partial - (1 << p_bits);
	}

	// A digit that could be any.
	int codeDigit(int p_digit)
	{
		if (m_coder.code(p_digit >= 8, 819))
		{
			return 8 + m_coder.code(p_digit & 1, 2048);
		}
		int l_digit = 0;
		for (int i = 2; i >= 0; i--)
		{
			l_digit = l_digit * 2 + m_coder.code((p_digit >> i) & 1, 2048);
		}
		return l_digit;
	}

	// The 256 parts that colors on screens have, as they are written in projects.
	static const std::vector<Atom>& getByteAtoms()
	{
		static const std::vector<Atom> s_atoms = [] {
			std::vector<Atom> l_atoms;
			for (int i = 0; i < 256; i++)
			{
				l_atoms.push_back(makeReal((float)i / 255.0f));
			}
			return l_atoms;
		}();
		return s_atoms;
	}

	void codeDigits(Atom& p_atom, uint32_t p_context, uint32_t p_similar)
	{
		const uint32_t l_isReal = p_atom.m_type == Atom::REAL;
		NumberStyle& l_last = m_styles[p_context];
		if (p_atom.m_text.size() > 15)
		{
			throw std::runtime_error("a number is too long");
		}
		p_atom.m_isNegative = ask<3>(Guesser::SIGN, { p_context, hash(p_context, l_last.m_isNegative), p_similar }, p_atom.m_isNegative);
		const int l_length = askNumber<5>(Guesser::LENGTH, { p_context, hash(p_context, l_last.m_length), p_similar, hash(p_similar, m_lastLength, l_isReal), hash(l_isReal, m_lastLength) },
			(int)p_atom.m_text.size(), 4);
		int l_whole = l_length;
		if (l_isReal)
		{
			// Almost all numbers have between 7 zeros behind the point and 6 digits in front of it.
			const bool l_isNear = p_atom.m_whole >= -7 && p_atom.m_whole <= 6;
			l_whole = askNumber<5>(Guesser::WHOLE, { p_context, hash(p_context, l_last.m_whole), p_similar, hash(p_similar, l_length), hash(1, l_length) }, l_isNear ? p_atom.m_whole + 8 : 15, 4) - 8;
			if (l_whole == 7)
			{
				if (std::abs(p_atom.m_whole) > 100)
				{
					throw std::runtime_error("a number is too big");
				}
				l_whole = askNumber<1>(Guesser::FAR_WHOLE, { 0 }, p_atom.m_whole + 128, 8) - 128;
			}
		}

		std::string l_digits;
		uint32_t l_before = 0;
		for (int i = 0; i < l_length; i++)
		{
			int l_digit = m_coder.isReading() ? 0 : p_atom.m_text[i] - '0';
			if (i < 3)
			{
				const int l_place = l_whole - i, l_rest = l_length - i;
				l_digit = askNumber<5>(Guesser::DIGIT, { hash(p_context, l_place, l_before), hash(p_similar, l_place, i), hash(i, l_length), hash(l_whole, l_rest, 5), hash(l_before, i, std::min(l_rest, 2)) }, l_digit, 4);
				if (l_digit > 9)
				{
					throw std::runtime_error("that is not a digit");
				}
				l_before = l_digit + 1;
			}
			else
			{
				l_digit = codeDigit(l_digit);
			}
			l_digits += (char)('0' + l_digit);
		}
		p_atom.m_text = l_digits;
		p_atom.m_whole = l_whole;
		if (l_isReal)
		{
			m_lastLength = l_length;
		}
		l_last = { p_atom.m_isNegative, l_length, l_whole };
	}

	void codeText(std::string& p_text, uint32_t p_context)
	{
		if (p_text.find('\0') != std::string::npos)
		{
			throw std::runtime_error("a text has its end in the middle");
		}
		std::string l_text;
		uint32_t l_word = 0;
		std::array<uint32_t, 6> l_last = {};
		while (true)
		{
			if (++m_newTextSize > NEW_TEXT_LIMIT)
			{
				throw std::runtime_error("there is too much text");
			}
			const std::array<uint32_t, 8> l_contexts = {
				hash(1, p_context, l_last[0]), hash(2, l_last[0], l_last[1]), hash(3, l_last[0], l_last[1], l_last[2]), hash(4, l_last[0], l_last[1], l_last[2], l_last[3]),
				hash(5, l_last[0], l_last[1], l_last[2], l_last[3], l_last[4], l_last[5]), hash(6, l_word, l_last[0]), hash(7, p_context, std::min(l_text.size(), (size_t)3)), hash(8, l_word, p_context),
			};
			const int l_known = !m_coder.isReading() && l_text.size() < p_text.size() ? (unsigned char)p_text[l_text.size()] : 0;
			const int l_byte = askNumber(Guesser::TEXT, l_contexts, l_known, 8);
			if (l_byte == 0)
			{
				break;
			}
			l_text += (char)l_byte;
			std::rotate(l_last.begin(), l_last.end() - 1, l_last.end());
			l_last[0] = l_byte;
			const bool l_isLetter = (l_byte >= 'a' && l_byte <= 'z') || (l_byte >= 'A' && l_byte <= 'Z') || (l_byte >= '0' && l_byte <= '9') || l_byte == '_';
			l_word = l_isLetter ? hash(l_word, l_byte) : 0;
		}
		p_text = l_text;
	}

	// Something that nobody could guess.
	Atom codeNew(Atom p_atom, uint32_t p_context, uint32_t p_similar)
	{
		p_atom.m_type = (Atom::Type)askNumber<3>(Guesser::TYPE, { p_context, p_similar, 0 }, p_atom.m_type, 3);
		if (p_atom.m_type == Atom::TEXT)
		{
			codeText(p_atom.m_text, p_similar);
		}
		if (p_atom.m_type == Atom::REAL)
		{
			// Colors that come from a list or an eyedropper. The other bytes are short anyway.
			const std::vector<Atom>& l_bytes = getByteAtoms();
			const bool l_isLong = !p_atom.m_isNegative && p_atom.m_text.size() >= 6;
			const auto l_byte = l_isLong ? std::find(l_bytes.begin(), l_bytes.end(), p_atom) : l_bytes.end();
			const bool l_isByte = ask<3>(Guesser::IS_BYTE, { p_context, p_similar, 0 }, l_byte != l_bytes.end());
			if (l_isByte)
			{
				return l_bytes[askNumber<3>(Guesser::BYTE, { p_context, p_similar, 0 }, l_byte != l_bytes.end() ? (int)(l_byte - l_bytes.begin()) : 0, 8)];
			}
		}
		if (p_atom.isNumber() || p_atom.m_type == Atom::LIST)
		{
			codeDigits(p_atom, p_context, p_similar);
		}
		return p_atom.finish();
	}

	void remember(uint32_t p_context, const Atom& p_atom)
	{
		std::vector<Atom>& l_atoms = m_memories[p_context].m_atoms;
		const auto l_same = std::find(l_atoms.begin(), l_atoms.end(), p_atom);
		if (l_same != l_atoms.end())
		{
			std::rotate(l_atoms.begin(), l_same, l_same + 1);
			return;
		}
		if (l_atoms.size() == MEMORY_SIZE)
		{
			l_atoms.pop_back();
		}
		l_atoms.insert(l_atoms.begin(), p_atom);
	}

	// p_context says exactly where the atom is, and p_similar which places are like it. p_guesses are what it could be.
	Atom codeAtom(const Atom& p_atom, uint32_t p_context, uint32_t p_similar, const std::vector<Atom>& p_guesses = {})
	{
		if (++m_atomCount > ATOM_LIMIT)
		{
			throw std::runtime_error("there is too much in it");
		}
		std::vector<Candidate> l_candidates;
		const auto l_add = [&](const Atom& p_candidate, uint32_t p_source) {
			const auto l_same = std::find_if(l_candidates.begin(), l_candidates.end(), [&](const Candidate& p_other) { return p_other.m_atom == p_candidate; });
			if (l_same == l_candidates.end())
			{
				l_candidates.push_back({ p_candidate, 1u << p_source, p_source });
			}
			else
			{
				l_same->m_sources |= 1u << p_source;
			}
		};
		for (size_t i = 0; i < p_guesses.size(); i++)
		{
			if (p_guesses[i].isNumber())
			{
				l_add(p_guesses[i], (uint32_t)i);
			}
		}
		const Memory& l_memory = m_memories[p_context];
		const uint32_t l_after = hash(p_context, 2, l_memory.m_last);
		for (size_t i = 0; i < l_memory.m_atoms.size(); i++)
		{
			l_add(l_memory.m_atoms[i], FROM_MEMORY + (uint32_t)std::min(i, (size_t)5));
		}
		for (const Atom& l_atom : m_memories[p_similar].m_atoms)
		{
			l_add(l_atom, FROM_SIMILAR);
		}

		size_t l_index = 0;
		while (l_index < l_candidates.size() && !(l_candidates[l_index].m_atom == p_atom))
		{
			l_index++;
		}
		const bool l_isNew = ask<5>(Guesser::NEW, { p_context, hash(p_context, m_news), hash(p_similar, m_news & 3), hash(p_similar, std::min(l_candidates.size(), (size_t)6)), l_after },
			l_index == l_candidates.size());
		m_news = (m_news * 2 + l_isNew) & 7;

		Atom l_atom;
		if (l_isNew)
		{
			l_atom = codeNew(p_atom, p_context, p_similar);
		}
		else
		{
			size_t i = 0;
			for (; i < l_candidates.size(); i++)
			{
				const Candidate& l_candidate = l_candidates[i];
				const uint32_t l_hash = l_candidate.m_atom.m_hash;
				if (ask<6>(Guesser::SAME, { hash(p_context, l_candidate.m_sources), hash(p_similar, l_candidate.m_sources), hash(l_candidate.m_firstSource, std::min(i, (size_t)8)),
					hash(p_context, l_hash), hash(p_similar, l_hash), hash(l_after, l_hash) }, i == l_index))
				{
					break;
				}
			}
			if (i == l_candidates.size())
			{
				throw std::runtime_error("nothing fits");
			}
			l_atom = l_candidates[i].m_atom;
		}

		if (l_atom.m_type == Atom::TEXT && (m_textSize += l_atom.m_text.size()) > TEXT_LIMIT)
		{
			throw std::runtime_error("there is too much text");
		}
		remember(p_context, l_atom);
		remember(p_similar, l_atom);
		m_memories[p_context].m_last = l_atom.m_hash;
		m_check = hash(m_check, l_atom.m_hash);
		return l_atom;
	}

	Json::Value codeList(const Json::Value& p_list, const Atom& p_start, uint32_t p_context, uint32_t p_similar, int p_depth)
	{
		static const Atom s_zero = makeAtom(Atom::REAL);
		const size_t l_size = (size_t)toWhole(p_start);
		if (p_start.m_isNegative || l_size > (size_t)ATOM_LIMIT)
		{
			throw std::runtime_error("a list is too long");
		}
		const bool l_isShort = l_size <= SHORT_LIST;
		const uint32_t l_slot = hash(p_similar, 7);
		const std::vector<Atom> l_last = m_lastLists[l_slot];
		std::vector<Atom> l_atoms;
		Json::Value l_list(Json::arrayValue);
		for (size_t i = 0; i < l_size; i++)
		{
			std::vector<Atom> l_guesses;
			if (l_isShort)
			{
				// Positions and colors are often like the one before, or have equal parts.
				const Atom l_neighbor = i < m_neighbor.size() ? m_neighbor[i] : Atom(), l_before = i ? l_atoms[i - 1] : Atom(), l_old = i < l_last.size() ? l_last[i] : Atom();
				l_guesses = { l_neighbor, negate(l_neighbor), l_before, negate(l_before), l_old, negate(l_old), s_zero };
			}
			Atom l_atom;
			const Json::Value& l_item = p_list.isArray() && i < p_list.size() ? p_list[(Json::ArrayIndex)i] : Json::Value::nullSingleton();
			l_list.append(codeValue(l_item, hash(p_context, l_isShort ? i + 10 : 9), hash(p_similar, l_isShort ? 0 : 1), p_depth + 1, true, l_guesses, l_atom));
			l_atoms.push_back(l_atom);
		}
		if (l_isShort)
		{
			m_lastLists[l_slot] = l_atoms;
			m_neighbor = l_atoms;
		}
		return l_list;
	}

	Json::Value codeObject(const Json::Value& p_object, uint32_t p_context, int p_depth, bool p_isInList)
	{
		Json::Value l_object(Json::objectValue);
		std::vector<std::string> l_keys;
		if (p_object.isObject())
		{
			l_keys = p_object.getMemberNames();
		}
		// What sort of thing it is says the most about the rest, so that comes first.
		if (p_isInList)
		{
			const auto l_key = std::find(l_keys.begin(), l_keys.end(), "type");
			const bool l_hasType = l_key != l_keys.end() && p_object["type"].isString();
			const Atom l_type = codeAtom(l_hasType ? toAtom(p_object["type"]) : Atom().finish(), hash(p_context, 8), 2);
			if (l_hasType)
			{
				l_keys.erase(l_key);
			}
			if (l_type.m_type == Atom::TEXT)
			{
				l_object["type"] = l_type.m_text;
			}
			p_context = hash(p_context, l_type.m_hash);
		}

		m_neighbor.clear();
		uint32_t l_before = 0;
		Atom l_from, l_to;
		for (size_t i = 0; ; i++)
		{
			const Atom l_key = codeAtom(i < l_keys.size() ? makeAtom(Atom::TEXT, l_keys[i]) : Atom().finish(), hash(p_context, l_before, 9), 3);
			if (l_key.m_type != Atom::TEXT)
			{
				return l_object;
			}
			l_before = l_key.m_hash;
			const uint32_t l_context = hash(p_context, l_before);
			const std::vector<Atom>& l_old = m_memories[l_context].m_atoms;
			const std::vector<Atom> l_guesses = { getMiddle(l_from, l_to), negate(l_from.isNumber() ? l_from : l_old.size() > 0 ? l_old[0] : Atom()), negate(l_old.size() > 1 ? l_old[1] : Atom()) };
			Atom l_atom;
			const Json::Value l_value = codeValue(i < l_keys.size() ? p_object[l_keys[i]] : Json::Value::nullSingleton(), l_context, hash(l_before, 10), p_depth + 1, false, l_guesses, l_atom);
			l_object[l_key.m_text] = l_value;
			if (l_key.m_text == "from")
			{
				l_from = l_atom;
			}
			if (l_key.m_text == "to")
			{
				l_to = l_atom;
			}
		}
	}

	Json::Value codeValue(const Json::Value& p_value, uint32_t p_context, uint32_t p_similar, int p_depth, bool p_isInList, const std::vector<Atom>& p_guesses, Atom& p_atom)
	{
		if (p_depth > DEPTH_LIMIT)
		{
			throw std::runtime_error("it is too deep");
		}
		p_atom = codeAtom(toAtom(p_value), p_context, p_similar, p_guesses);
		if (p_atom.m_type == Atom::LIST)
		{
			return codeList(p_value, p_atom, p_context, p_similar, p_depth);
		}
		if (p_atom.m_type == Atom::OBJECT)
		{
			return codeObject(p_value, p_context, p_depth, p_isInList);
		}
		return toJson(p_atom);
	}
public:
	explicit ProjectCoder(const std::string* p_input) : m_coder(p_input) {}

	void learn(const Json::Value& p_project)
	{
		m_coder.setMuted(true);
		code(p_project);
		m_coder.setMuted(false);
		m_atomCount = 0;
		m_newTextSize = 0;
		m_textSize = 0;
		m_check = 0;
	}

	Json::Value code(const Json::Value& p_project)
	{
		Atom l_atom;
		return codeValue(p_project, 1, 1, 0, false, {}, l_atom);
	}

	// Something that only comes out the same if all atoms did.
	uint32_t getCheck() const
	{
		return m_check & 0xFFFF;
	}

	std::string finish()
	{
		return m_coder.finish();
	}
};

// Counts instead of naming things, because small numbers that come again and again are easy to guess: IDs become how many free
// ones there are below, wires how many nodes ago they start, and positions the way from the first input or the node before.
static void makeRelative(Json::Value& p_items, bool p_isBack)
{
	if (p_items.size() > ITEM_LIMIT)
	{
		throw std::runtime_error("there are too many nodes");
	}
	const auto l_read = [](const Json::Value& p_number) {
		if (p_number.type() != Json::intValue && p_number.type() != Json::uintValue)
		{
			throw std::runtime_error("that is not a whole number");
		}
		return p_number.asInt64();
	};
	const auto l_readSmall = [&](const Json::Value& p_number) {
		const Json::Int64 l_number = l_read(p_number);
		if (std::abs(l_number) > 1000000000)
		{
			throw std::runtime_error("a number is too big");
		}
		return l_number;
	};
	std::set<Json::Int64> l_IDs;
	std::vector<Json::Int64> l_order;
	std::unordered_set<Json::Int64> l_used;
	std::unordered_map<Json::Int64, std::array<Json::Int64, 2>> l_places;
	for (Json::Value& l_item : p_items)
	{
		if (!l_item.isObject())
		{
			throw std::runtime_error("that is not a node");
		}
		Json::Int64 l_ID = l_readSmall(l_item["id"]);
		const Json::Int64 l_saved = l_ID;
		if (p_isBack)
		{
			for (const Json::Int64 l_other : l_IDs)
			{
				l_ID += l_other <= l_ID;
			}
		}
		else
		{
			l_item["id"] = l_saved - (Json::Int64)std::distance(l_IDs.begin(), l_IDs.lower_bound(l_ID));
		}
		if (p_isBack)
		{
			l_item["id"] = l_ID;
		}

		Json::Int64 l_first = l_order.empty() ? -1 : l_order.back();
		if (l_item.isMember("inputs"))
		{
			// The ones that nothing uses yet come first, and of those the last one.
			std::vector<Json::Int64> l_sources(l_order.rbegin(), l_order.rend());
			std::stable_partition(l_sources.begin(), l_sources.end(), [&](Json::Int64 p_ID) { return !l_used.count(p_ID); });
			bool l_isFirst = true;
			if (!l_item["inputs"].isArray())
			{
				throw std::runtime_error("the inputs are not a list");
			}
			for (Json::Value& l_input : l_item["inputs"])
			{
				if (l_input.isNull())
				{
					continue;
				}
				Json::Int64 l_source = p_isBack ? l_read(l_input) : l_readSmall(l_input);
				if (p_isBack)
				{
					if (l_source < 0 || (l_source % 2 == 0 && l_source / 2 >= (Json::Int64)l_sources.size()))
					{
						throw std::runtime_error("a wire starts nowhere");
					}
					const Json::Int64 l_half = l_source / 2;
					l_source = l_source % 2 == 0 ? l_sources[(size_t)l_half] : l_ID + (l_half % 2 ? -(l_half + 1) / 2 : l_half / 2);
					l_input = l_source;
				}
				else
				{
					// Even numbers are for nodes that came already, and odd ones for the others.
					const auto l_found = std::find(l_sources.begin(), l_sources.end(), l_source);
					const Json::Int64 l_way = l_source - l_ID;
					l_input = l_found != l_sources.end() ? 2 * (Json::Int64)std::distance(l_sources.begin(), l_found) : 2 * (l_way < 0 ? -2 * l_way - 1 : 2 * l_way) + 1;
				}
				if (l_isFirst && l_places.count(l_source))
				{
					l_first = l_source;
				}
				l_isFirst = false;
				l_used.insert(l_source);
			}
		}

		if (l_item.isMember("at"))
		{
			Json::Value& l_at = l_item["at"];
			if (!l_at.isArray() || l_at.size() != 2)
			{
				throw std::runtime_error("that is not a position");
			}
			const auto l_place = l_places.find(l_first);
			const std::array<Json::Int64, 2> l_from = l_place == l_places.end() ? std::array<Json::Int64, 2>{ 0, 0 } : l_place->second;
			std::array<Json::Int64, 2> l_here;
			for (Json::ArrayIndex i = 0; i < 2; i++)
			{
				const Json::Int64 l_number = l_readSmall(l_at[i]);
				l_here[i] = p_isBack ? l_from[i] + l_number : l_number;
				l_at[i] = p_isBack ? l_here[i] : l_number - l_from[i];
			}
			l_places[l_ID] = l_here;
		}
		if (l_item["type"].isString() && l_item["type"].asString() == "Object node")
		{
			l_used.insert(l_ID);
		}
		l_IDs.insert(l_ID);
		l_order.push_back(l_ID);
	}
}

static void makeRelative(Json::Value& p_project, const char* p_key, bool p_isBack)
{
	if (p_project.isObject() && p_project.isMember(p_key))
	{
		if (!p_project[p_key].isArray())
		{
			throw std::runtime_error("that is not a list");
		}
		makeRelative(p_project[p_key], p_isBack);
	}
}

static Json::Value parse(const std::string& p_text)
{
	Json::Value l_project;
	const std::unique_ptr<Json::CharReader> l_reader(Json::CharReaderBuilder().newCharReader());
	if (!l_reader->parse(p_text.data(), p_text.data() + p_text.size(), &l_project, nullptr))
	{
		throw std::runtime_error("it isn't a project");
	}
	return l_project;
}

// The same as in ProjectSaver. If they ever differ, links get longer but stay right.
static std::string write(const Json::Value& p_project)
{
	Json::StreamWriterBuilder l_writer;
	l_writer["indentation"] = "";
	l_writer["precision"] = 7;
	return Json::writeString(l_writer, p_project);
}

static Json::Value codeProject(ProjectCoder& p_coder, Json::Value p_project, bool p_isReading)
{
	for (const char* l_text : SHARE_LINK_PRIMER)
	{
		Json::Value l_primer = parse(l_text);
		makeRelative(l_primer, "nodes", false);
		makeRelative(l_primer, "materials", false);
		p_coder.learn(l_primer);
	}
	if (!p_isReading)
	{
		makeRelative(p_project, "nodes", false);
		makeRelative(p_project, "materials", false);
	}
	Json::Value l_project = p_coder.code(p_project);
	if (p_isReading)
	{
		makeRelative(l_project, "nodes", true);
		makeRelative(l_project, "materials", true);
	}
	return l_project;
}

static std::string packByGuessing(const std::string& p_text)
{
	ProjectCoder l_coder(nullptr);
	codeProject(l_coder, parse(p_text), false);
	const uint32_t l_check = l_coder.getCheck();
	return GUESSING_FORMAT + toCharacters(std::string{ (char)(l_check >> 8), (char)(l_check & 255) } + l_coder.finish());
}

static std::string unpackByGuessing(const std::string& p_bytes)
{
	if (p_bytes.size() < 2)
	{
		throw std::runtime_error("it is too short");
	}
	const std::string l_input = p_bytes.substr(2);
	ProjectCoder l_coder(&l_input);
	const Json::Value l_project = codeProject(l_coder, Json::Value(), true);
	if (l_coder.getCheck() != (((uint32_t)(unsigned char)p_bytes[0] << 8) | (unsigned char)p_bytes[1]))
	{
		throw std::runtime_error("something in it is wrong");
	}
	return write(l_project);
}

// ZLIB

static std::string packWithZlib(const std::string& p_text)
{
	LodePNGCompressSettings l_settings;
	lodepng_compress_settings_init(&l_settings);
	l_settings.windowsize = 32768;
	l_settings.nicematch = 258;

	unsigned char* l_compressed = nullptr;
	size_t l_size = 0;
	const unsigned l_error = lodepng_zlib_compress(&l_compressed, &l_size, (const unsigned char*)p_text.data(), p_text.size(), &l_settings);
	const std::string l_packed = l_error ? "" : ZLIB_FORMAT + toCharacters(std::string((const char*)l_compressed, l_size));
	std::free(l_compressed);
	return l_packed;
}

static std::string unpackWithZlib(const std::string& p_bytes)
{
	LodePNGDecompressSettings l_settings;
	lodepng_decompress_settings_init(&l_settings);
	l_settings.max_output_size = SIZE_LIMIT;
	unsigned char* l_text = nullptr;
	size_t l_size = 0;
	const unsigned l_error = lodepng_zlib_decompress(&l_text, &l_size, (const unsigned char*)p_bytes.data(), p_bytes.size(), &l_settings);
	const std::string l_result = l_error ? "" : std::string((const char*)l_text, l_size);
	std::free(l_text);
	return l_result;
}

std::string ShareLink::pack(const std::string& p_text)
{
	try
	{
		// A link that doesn't open the same scene would be worse than a long one.
		const std::string l_packed = packByGuessing(p_text);
		if (unpack(l_packed) == p_text)
		{
			return l_packed;
		}
	}
	catch (const std::exception&)
	{
		// It is too big or has something in it that projects never have.
	}
	return packWithZlib(p_text);
}

std::string ShareLink::unpack(const std::string& p_packed)
{
	std::string l_bytes;
	if (p_packed.empty() || p_packed.size() > SIZE_LIMIT || !toBytes(p_packed, l_bytes))
	{
		return "";
	}
	if (p_packed[0] == ZLIB_FORMAT)
	{
		return unpackWithZlib(l_bytes);
	}
	try
	{
		return p_packed[0] == GUESSING_FORMAT ? unpackByGuessing(l_bytes) : "";
	}
	catch (const std::exception&)
	{
		return "";
	}
}

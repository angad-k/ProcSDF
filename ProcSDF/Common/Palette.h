#pragma once

// Colors that look good here, as 0xRRGGBB. The first three rows have the same hues: bright, light and dark.
namespace Palette
{
	const int ROWS = 4;
	const int COLUMNS = 8;
	const unsigned int COLORS[ROWS][COLUMNS] = {
		{ 0xFF5D6C, 0xFF9F5A, 0xFFC857, 0x7ED957, 0x4ECDC4, 0x5DA9FF, 0xB084FF, 0xFF6B9D },
		{ 0xFFB3BA, 0xFFD3A5, 0xFFF0A8, 0xC6F1C0, 0xB8F0EA, 0xBFE0FF, 0xDCCBFF, 0xFFC2DA },
		{ 0xB3203A, 0xC9551B, 0xC98A00, 0x2E8B3D, 0x14807A, 0x1F5FBF, 0x5B3BB5, 0xB0246B },
		{ 0xFFFFFF, 0xD9D6E3, 0x8E8A9E, 0x3B3748, 0x14121C, 0x6B4226, 0xD9B48F, 0xE6B422 },
	};

	// Red, green or blue, from 0 to 1.
	inline float getChannel(unsigned int p_color, int p_index)
	{
		return (float)((p_color >> (16 - 8 * p_index)) & 255) / 255.0f;
	}
}

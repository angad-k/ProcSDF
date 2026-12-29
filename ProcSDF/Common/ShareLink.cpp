#include "Common/ShareLink.h"
#include <cstdlib>
#include <LodePNG/lodepng.h>

// Goes in front, so that later versions can pack scenes in another way and still open these.
static const char FORMAT = '1';
static const char* const CHARACTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
// Much more than any scene needs. Without it, a tiny link could fill up the memory.
static const size_t SIZE_LIMIT = 16 * 1024 * 1024;

std::string ShareLink::pack(const std::string& p_text)
{
	LodePNGCompressSettings l_settings;
	lodepng_compress_settings_init(&l_settings);
	l_settings.windowsize = 32768;
	l_settings.nicematch = 258;

	unsigned char* l_compressed = nullptr;
	size_t l_size = 0;
	if (lodepng_zlib_compress(&l_compressed, &l_size, (const unsigned char*)p_text.data(), p_text.size(), &l_settings))
	{
		std::free(l_compressed);
		return "";
	}

	std::string l_packed(1, FORMAT);
	unsigned l_bits = 0;
	int l_bitCount = 0;
	for (size_t i = 0; i < l_size; i++)
	{
		l_bits = (l_bits << 8) | l_compressed[i];
		l_bitCount += 8;
		while (l_bitCount >= 6)
		{
			l_bitCount -= 6;
			l_packed += CHARACTERS[(l_bits >> l_bitCount) & 63];
		}
	}
	if (l_bitCount > 0)
	{
		l_packed += CHARACTERS[(l_bits << (6 - l_bitCount)) & 63];
	}
	std::free(l_compressed);
	return l_packed;
}

std::string ShareLink::unpack(const std::string& p_packed)
{
	if (p_packed.empty() || p_packed[0] != FORMAT)
	{
		return "";
	}

	const std::string l_characters = CHARACTERS;
	std::string l_compressed;
	unsigned l_bits = 0;
	int l_bitCount = 0;
	for (size_t i = 1; i < p_packed.size(); i++)
	{
		const size_t l_value = l_characters.find(p_packed[i]);
		if (l_value == std::string::npos)
		{
			return "";
		}
		l_bits = (l_bits << 6) | (unsigned)l_value;
		l_bitCount += 6;
		if (l_bitCount >= 8)
		{
			l_bitCount -= 8;
			l_compressed += (char)((l_bits >> l_bitCount) & 255);
		}
	}

	LodePNGDecompressSettings l_settings;
	lodepng_decompress_settings_init(&l_settings);
	l_settings.max_output_size = SIZE_LIMIT;
	unsigned char* l_text = nullptr;
	size_t l_size = 0;
	const unsigned l_error = lodepng_zlib_decompress(&l_text, &l_size, (const unsigned char*)l_compressed.data(), l_compressed.size(), &l_settings);
	const std::string l_result = l_error ? "" : std::string((const char*)l_text, l_size);
	std::free(l_text);
	return l_result;
}

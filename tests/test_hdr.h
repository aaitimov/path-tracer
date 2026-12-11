#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

/* The bytes of a Radiance HDR (.hdr) file of width x height texels, `rgb` 3 floats per texel row by
 * row from the top, stored flat (not run-length encoded). RGBE keeps 8 bits of mantissa: values
 * such as 0.25, 0.5, 1, 2 and 3 are stored exactly (readers decode to the middle of the step, so
 * they read back within 1/256 of the texel's largest channel). */
inline std::string hdrFile(unsigned width, unsigned height, const std::vector<float> &rgb)
{
	std::string bytes = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y " + std::to_string(height) +
						" +X " + std::to_string(width) + "\n";
	for (std::size_t i = 0; i + 2 < rgb.size(); i += 3)
	{
		const float largest = std::fmax(rgb[i], std::fmax(rgb[i + 1], rgb[i + 2]));
		if (largest < 1e-32f)
		{
			bytes += std::string(4, '\0');
			continue;
		}
		int exponent = 0;
		const float scale = std::frexp(largest, &exponent) * 256.f / largest;
		for (int c = 0; c < 3; ++c)
		{
			bytes += static_cast<char>(static_cast<std::uint8_t>(rgb[i + c] * scale));
		}
		bytes += static_cast<char>(static_cast<std::uint8_t>(exponent + 128));
	}
	return bytes;
}

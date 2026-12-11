#include "texture.h"
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

// stb_image's implementation is compiled in src/stb_image.cpp.
#include <stb_image.h>

const std::vector<float> &srgbToLinearTable()
{
	static const std::vector<float> table = [] {
		std::vector<float> values(256);
		for (std::size_t i = 0; i < values.size(); ++i)
		{
			const double c = static_cast<double>(i) / 255.0;
			values[i] =
				static_cast<float>(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
		}
		return values;
	}();
	return table;
}

Texture::Texture(unsigned width, unsigned height, std::vector<std::uint32_t> texels)
	: m_width(width), m_height(height), m_texels(std::move(texels))
{
	if (width == 0 || height == 0)
	{
		throw std::invalid_argument("A texture must not be empty");
	}
	if (static_cast<std::uint64_t>(width) * height > std::numeric_limits<std::uint32_t>::max() ||
		m_texels.size() != static_cast<std::size_t>(width) * height)
	{
		throw std::invalid_argument("A texture's texels must be width x height of them");
	}
}

namespace
{
// Four 8-bit channels per texel from stb_image, packed; frees them.
Texture fromPixels(stbi_uc *loaded, int width, int height, const std::string &name)
{
	const std::unique_ptr<stbi_uc, void (*)(void *)> pixels(loaded, stbi_image_free);
	if (pixels == nullptr)
	{
		throw std::runtime_error("cannot read the image '" + name + "': " + stbi_failure_reason());
	}
	const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
	std::vector<std::uint32_t> texels(count);
	for (std::size_t i = 0; i < count; ++i)
	{
		const stbi_uc *p = pixels.get() + 4 * i;
		texels[i] = static_cast<std::uint32_t>(p[0]) | static_cast<std::uint32_t>(p[1]) << 8u |
					static_cast<std::uint32_t>(p[2]) << 16u |
					static_cast<std::uint32_t>(p[3]) << 24u;
	}
	return {static_cast<unsigned>(width), static_cast<unsigned>(height), std::move(texels)};
}

[[noreturn]] void refuseHdr(const std::string &name)
{
	// stb_image would turn a high dynamic range file into 8 bits with its own curve, clipped at 1:
	// wrong for a colour read as sRGB.
	throw std::runtime_error("the image '" + name +
							 "' is high dynamic range (.hdr), which a material's texture cannot "
							 "be: use an 8-bit image");
}
} // namespace

Texture Texture::load(const std::string &path)
{
	if (stbi_is_hdr(path.c_str()) != 0)
	{
		refuseHdr(path);
	}
	int width = 0;
	int height = 0;
	int channels = 0;
	// Four channels whatever the file has: stbi fills in a missing alpha (and grey as r = g = b).
	stbi_uc *pixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
	return fromPixels(pixels, width, height, path);
}

Texture Texture::decode(const unsigned char *bytes, std::size_t size, const std::string &name)
{
	if (size > static_cast<std::size_t>(std::numeric_limits<int>::max()))
	{
		throw std::runtime_error("the image '" + name + "' is too large");
	}
	const int length = static_cast<int>(size);
	if (stbi_is_hdr_from_memory(bytes, length) != 0)
	{
		refuseHdr(name);
	}
	int width = 0;
	int height = 0;
	int channels = 0;
	stbi_uc *pixels = stbi_load_from_memory(bytes, length, &width, &height, &channels, 4);
	return fromPixels(pixels, width, height, name);
}

unsigned Texture::width() const
{
	return m_width;
}

unsigned Texture::height() const
{
	return m_height;
}

const std::vector<std::uint32_t> &Texture::texels() const
{
	return m_texels;
}

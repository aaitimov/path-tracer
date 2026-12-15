#include "texture.h"
#include <algorithm>
#include <array>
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

namespace
{
// A level's texels as linear values, four channels (r, g, b, a) each.
using LinearTexels = std::vector<std::array<float, 4>>;

LinearTexels decodeTexels(const Texture &texture, TextureEncoding encoding)
{
	const std::vector<float> &srgb = srgbToLinearTable();
	LinearTexels values;
	values.reserve(texture.texels().size());
	for (const std::uint32_t packed : texture.texels())
	{
		std::array<float, 4> value{};
		for (unsigned c = 0; c < 4; ++c)
		{
			const std::uint32_t byte = (packed >> (8u * c)) & 0xffu;
			// Alpha is never sRGB.
			value[c] = encoding == TextureEncoding::srgb && c < 3
						   ? srgb[byte]
						   : static_cast<float>(byte) / 255.f;
		}
		values.push_back(value);
	}
	return values;
}

// The 8-bit sRGB value whose linear value is nearest to `linear`.
std::uint32_t encodeSrgb(float linear)
{
	const std::vector<float> &table = srgbToLinearTable();
	const auto above = std::lower_bound(table.begin(), table.end(), linear);
	if (above == table.begin())
	{
		return 0u;
	}
	if (above == table.end())
	{
		return 255u;
	}
	const auto below = above - 1;
	const auto nearest = linear - *below <= *above - linear ? below : above;
	return static_cast<std::uint32_t>(nearest - table.begin());
}

std::uint32_t encodeTexel(const std::array<float, 4> &value, TextureEncoding encoding)
{
	std::uint32_t packed = 0;
	for (unsigned c = 0; c < 4; ++c)
	{
		const float v = std::clamp(value[c], 0.f, 1.f);
		const std::uint32_t byte = encoding == TextureEncoding::srgb && c < 3
									   ? encodeSrgb(v)
									   : static_cast<std::uint32_t>(std::lround(v * 255.f));
		packed |= byte << (8u * c);
	}
	return packed;
}
} // namespace

std::vector<Texture> mipmapLevels(const Texture &texture, TextureEncoding encoding)
{
	std::vector<Texture> levels{texture};
	// Each level is averaged from the linear values of the one before, not from its 8-bit texels,
	// so that rounding does not add up over the levels.
	LinearTexels values = decodeTexels(texture, encoding);
	unsigned width = texture.width();
	unsigned height = texture.height();
	while (width > 1 || height > 1)
	{
		const unsigned w = std::max(width / 2, 1u);
		const unsigned h = std::max(height / 2, 1u);
		LinearTexels next(static_cast<std::size_t>(w) * h);
		std::vector<std::uint32_t> texels(next.size());
		for (unsigned y = 0; y < h; ++y)
		{
			// The texels of the level before that this one covers: 2, or 3 for the last of an odd
			// size.
			const unsigned y0 = y * height / h;
			const unsigned y1 = (y + 1) * height / h;
			for (unsigned x = 0; x < w; ++x)
			{
				const unsigned x0 = x * width / w;
				const unsigned x1 = (x + 1) * width / w;
				std::array<float, 4> sum{};
				for (unsigned sy = y0; sy < y1; ++sy)
				{
					for (unsigned sx = x0; sx < x1; ++sx)
					{
						const std::array<float, 4> &v =
							values[static_cast<std::size_t>(sy) * width + sx];
						for (unsigned c = 0; c < 4; ++c)
						{
							sum[c] += v[c];
						}
					}
				}
				const auto count = static_cast<float>((x1 - x0) * (y1 - y0));
				std::array<float, 4> &mean = next[static_cast<std::size_t>(y) * w + x];
				for (unsigned c = 0; c < 4; ++c)
				{
					mean[c] = sum[c] / count;
				}
				texels[static_cast<std::size_t>(y) * w + x] = encodeTexel(mean, encoding);
			}
		}
		levels.emplace_back(w, h, std::move(texels));
		values = std::move(next);
		width = w;
		height = h;
	}
	return levels;
}

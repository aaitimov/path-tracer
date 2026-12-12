#include "image.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <stb_image_write.h>

Image::Image(unsigned width, unsigned height)
	: m_width(width), m_height(height), m_values(static_cast<std::size_t>(width) * height)
{
}

const Color &Image::at(unsigned x, unsigned y) const
{
	return m_values[static_cast<std::size_t>(y) * m_width + x];
}

void Image::set(unsigned x, unsigned y, const Color &c)
{
	m_values[static_cast<std::size_t>(y) * m_width + x] = c;
}

Color *Image::data()
{
	return m_values.data();
}

const Color *Image::data() const
{
	return m_values.data();
}

unsigned Image::width() const
{
	return m_width;
}

void Image::clear()
{
	std::fill(m_values.begin(), m_values.end(), Color(0.f, 0.f, 0.f));
}

unsigned Image::height() const
{
	return m_height;
}

void Image::forEach(std::function<void(unsigned, unsigned)> callback) const
{
	// One worker per hardware thread, each taking the next unrendered row from a shared counter.
	// Rows differ a lot in cost, so fixed bands left some threads idle while others were still
	// working. Callers that need reproducible output must not depend on which thread gets which
	// pixel. hardware_concurrency() may return 0 when the core count is unknown; fall back to the
	// four threads this used to use rather than rendering on one.
	constexpr unsigned kFallbackWorkers = 4;
	const unsigned hardwareThreads = std::thread::hardware_concurrency();
	const unsigned workers =
		std::max(1u, std::min(hardwareThreads == 0 ? kFallbackWorkers : hardwareThreads, m_height));
	// 64 bit so the counter cannot wrap, whatever the height.
	std::atomic<std::uint64_t> nextRow{0};

	auto work = [&] {
		for (std::uint64_t y = nextRow++; y < m_height; y = nextRow++)
		{
			for (unsigned x = 0; x < m_width; x++)
			{
				callback(x, static_cast<unsigned>(y));
			}
		}
	};

	std::vector<std::thread> threads;
	threads.reserve(workers - 1);
	for (unsigned i = 1; i < workers; i++)
	{
		threads.emplace_back(work);
	}
	work(); // the calling thread works too
	for (std::thread &t : threads)
	{
		t.join();
	}
}

float displayValue(float light, const DisplayOptions &display)
{
	float x = light;
	if (display.exposure != 0.f)
	{
		x *= std::exp2(display.exposure);
	}
	if (display.toneMap == ToneMap::Filmic && x > 0.f)
	{
		// Narkowicz's fit of the ACES film curve: dark values nearly linear (slightly darkened),
		// bright ones rolling off smoothly, reaching white at about 7.2 (it would go on to 1.03,
		// and is cut off at 1 like the rest). Past 8 it is white; that also keeps infinity from
		// giving inf / inf.
		x = x >= 8.f ? 1.f : x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f);
	}
	// The comparisons are false for NaN, which gives 0.
	return x > 0.f ? (x < 1.f ? x : 1.f) : 0.f;
}

namespace
{
unsigned char colorComponentToByte(float color, float gamma = 2.2f)
{
	return static_cast<unsigned char>(std::lround(std::pow(color, 1.0f / gamma) * 255.f));
}

// The channel as a byte; for the default display exactly the old clamp and gamma encoding.
unsigned char displayByte(float light, const DisplayOptions &display)
{
	return colorComponentToByte(displayValue(light, display));
}
} // namespace

void toRgba8(const Image &image, std::vector<unsigned char> &out, const DisplayOptions &display)
{
	out.resize(static_cast<std::size_t>(image.width()) * image.height() * 4);
	std::size_t i = 0;
	for (unsigned y = 0; y < image.height(); y++)
	{
		for (unsigned x = 0; x < image.width(); x++)
		{
			const Color &c = image.at(x, y);
			out[i++] = displayByte(c.r, display);
			out[i++] = displayByte(c.g, display);
			out[i++] = displayByte(c.b, display);
			out[i++] = 255;
		}
	}
}

void encodePng(const Image &image, std::ostream &out, const DisplayOptions &display)
{
	const unsigned width = image.width();
	const unsigned height = image.height();
	std::vector<unsigned char> rgb(static_cast<std::size_t>(width) * height * 3);
	std::size_t i = 0;
	for (unsigned y = 0; y < height; y++)
	{
		for (unsigned x = 0; x < width; x++)
		{
			const Color &c = image.at(x, y);
			rgb[i++] = displayByte(c.r, display);
			rgb[i++] = displayByte(c.g, display);
			rgb[i++] = displayByte(c.b, display);
		}
	}
	const auto write = [](void *context, void *data, int size) {
		static_cast<std::ostream *>(context)->write(static_cast<const char *>(data), size);
	};
	if (stbi_write_png_to_func(write, &out, static_cast<int>(width), static_cast<int>(height), 3,
							   rgb.data(), static_cast<int>(width * 3)) == 0)
	{
		out.setstate(std::ios::failbit);
	}
}

namespace
{
std::string lowerCaseExtension(const std::filesystem::path &path)
{
	std::string extension = path.extension().u8string();
	std::transform(extension.begin(), extension.end(), extension.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return extension;
}
} // namespace

bool isImageFileName(const std::filesystem::path &path)
{
	const std::string extension = lowerCaseExtension(path);
	return extension == ".png";
}

void saveImage(const Image &image, const std::filesystem::path &path, const DisplayOptions &display)
{
	if (!isImageFileName(path))
	{
		throw std::invalid_argument("Cannot save " + path.u8string() +
									": the name must end in .png");
	}
	std::ofstream out(path, std::ios::binary);
	encodePng(image, out, display);
	out.flush();
	if (!out)
	{
		throw std::runtime_error("Could not write " + path.u8string());
	}
}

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

void encodeBmp(const Image &image, std::ostream &out, const DisplayOptions &display)
{
	unsigned width = image.width();
	unsigned height = image.height();

	// BMP rows are padded to a multiple of 4 bytes.
	const unsigned rowPadding = (4 - (3 * width) % 4) % 4;
	unsigned fileSize = 54 + (3 * width + rowPadding) * height;

	unsigned char bmpFileHeader[14];
	unsigned char bmpInfoHeader[40];

	bmpFileHeader[0] = static_cast<unsigned char>('B');
	bmpFileHeader[1] = static_cast<unsigned char>('M');
	// Size of file, 4 bytes
	bmpFileHeader[2] = static_cast<unsigned char>(fileSize);
	bmpFileHeader[3] = static_cast<unsigned char>(fileSize >> 8);
	bmpFileHeader[4] = static_cast<unsigned char>(fileSize >> 16);
	bmpFileHeader[5] = static_cast<unsigned char>(fileSize >> 24);
	// Reserved, 2 bytes
	bmpFileHeader[6] = 0;
	bmpFileHeader[7] = 0;
	// Reserved, 2 bytes
	bmpFileHeader[8] = 0;
	bmpFileHeader[9] = 0;
	// Offset, 4 bytes
	bmpFileHeader[10] = 54;
	bmpFileHeader[11] = 0;
	bmpFileHeader[12] = 0;
	bmpFileHeader[13] = 0;

	// Size of information header, 4 bytes
	bmpInfoHeader[0] = 40;
	bmpInfoHeader[1] = 0;
	bmpInfoHeader[2] = 0;
	bmpInfoHeader[3] = 0;
	// Image width, 4 bytes
	bmpInfoHeader[4] = static_cast<unsigned char>(width);
	bmpInfoHeader[5] = static_cast<unsigned char>(width >> 8);
	bmpInfoHeader[6] = static_cast<unsigned char>(width >> 16);
	bmpInfoHeader[7] = static_cast<unsigned char>(width >> 24);
	// Image height, 4 bytes
	bmpInfoHeader[8] = static_cast<unsigned char>(height);
	bmpInfoHeader[9] = static_cast<unsigned char>(height >> 8);
	bmpInfoHeader[10] = static_cast<unsigned char>(height >> 16);
	bmpInfoHeader[11] = static_cast<unsigned char>(height >> 24);
	// Number of colour planes, 2 bytes
	bmpInfoHeader[12] = 1;
	bmpInfoHeader[13] = 0;
	// Number of bits per pixel, 2 bytes
	bmpInfoHeader[14] = 24;
	bmpInfoHeader[15] = 0;

	for (int i = 16; i < 40; i++)
	{
		bmpInfoHeader[i] = 0;
	}

	out.write((char *)bmpFileHeader, 14);
	out.write((char *)bmpInfoHeader, 40);

	const char padding[3] = {0, 0, 0};

	// Pixels are stored bottom-up
	for (unsigned row = 0; row < height; row++)
	{
		const unsigned y = height - 1 - row;
		for (unsigned x = 0; x < width; x++)
		{
			const Color &c = image.at(x, y);
			unsigned char bgr[3] = {displayByte(c.b, display), displayByte(c.g, display),
									displayByte(c.r, display)};
			out.write((char *)bgr, 3);
		}
		out.write(padding, rowPadding);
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
std::string lowerCaseExtension(const std::string &path)
{
	std::string extension = std::filesystem::u8path(path).extension().u8string();
	std::transform(extension.begin(), extension.end(), extension.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return extension;
}
} // namespace

bool isImageFileName(const std::string &path)
{
	const std::string extension = lowerCaseExtension(path);
	return extension == ".png" || extension == ".bmp";
}

void saveImage(const Image &image, const std::string &path, const DisplayOptions &display)
{
	const std::filesystem::path file = std::filesystem::u8path(path);
	const std::string extension = lowerCaseExtension(path);
	if (!isImageFileName(path))
	{
		throw std::invalid_argument("Cannot save " + path + ": the name must end in .png or .bmp");
	}
	std::ofstream out(file, std::ios::binary);
	if (extension == ".png")
	{
		encodePng(image, out, display);
	}
	else
	{
		encodeBmp(image, out, display);
	}
	out.flush();
	if (!out)
	{
		throw std::runtime_error("Could not write " + path);
	}
}

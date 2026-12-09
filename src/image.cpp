#include "image.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <thread>
#include <vector>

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

inline unsigned char colorComponentToByte(float color, float gamma = 2.2f)
{
	return static_cast<unsigned char>(std::lround(std::pow(color, 1.0f / gamma) * 255.f));
}

void toRgba8(const Image &image, std::vector<unsigned char> &out)
{
	out.resize(static_cast<std::size_t>(image.width()) * image.height() * 4);
	std::size_t i = 0;
	for (unsigned y = 0; y < image.height(); y++)
	{
		for (unsigned x = 0; x < image.width(); x++)
		{
			Color c = image.at(x, y);
			c.clamp();
			out[i++] = colorComponentToByte(c.r);
			out[i++] = colorComponentToByte(c.g);
			out[i++] = colorComponentToByte(c.b);
			out[i++] = 255;
		}
	}
}

void encodeBmp(const Image &image, std::ostream &out)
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
			Color c = image.at(x, y);
			c.clamp();
			unsigned char bgr[3] = {colorComponentToByte(c.b), colorComponentToByte(c.g),
									colorComponentToByte(c.r)};
			out.write((char *)bgr, 3);
		}
		out.write(padding, rowPadding);
	}
}

#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <filesystem>
#include <iosfwd>
#include <vector>
#include "color.h"

class Image
{
private:
	unsigned m_width, m_height;
	std::vector<Color> m_values;

public:
	Image(unsigned width, unsigned height);

	const Color &at(unsigned x, unsigned y) const;

	void set(unsigned x, unsigned y, const Color &c);

	/* Sets every pixel to black. */
	void clear();

	/* The pixels, row by row from the top left: width() * height() of them. */
	Color *data();
	const Color *data() const;

	unsigned width() const;

	unsigned height() const;

	void forEach(std::function<void(unsigned, unsigned)> callback) const;
};

/* How the image's light (any value from 0 up) becomes a displayable colour in [0, 1], before gamma
 * encoding: scaled by 2^exposure, then tone mapped. */
enum class ToneMap : std::uint8_t
{
	Clip,	// cut off at 1: values above it are white (the default, and the exact image below 1)
	Filmic, // a smooth curve, like film's: bright values roll off, reaching white at about 7.2
			// (Narkowicz's fit of the ACES curve)
};

struct DisplayOptions
{
	float exposure = 0.f; // in stops: +1 doubles the light, -1 halves it
	ToneMap toneMap = ToneMap::Clip;
};

/* One channel of light as displayed, in [0, 1] (before gamma encoding). NaN gives 0. */
float displayValue(float light, const DisplayOptions &display);

/* Writes the image as a 24-bit BMP: each channel scaled, tone mapped (displayValue) and gamma
 * encoded. */
void encodeBmp(const Image &image, std::ostream &out, const DisplayOptions &display = {});

/* Writes the image as a PNG (8 bits per channel, RGB), with the same values as encodeBmp. */
void encodePng(const Image &image, std::ostream &out, const DisplayOptions &display = {});

/* Whether saveImage can write `path`: it ends in .png or .bmp, in any case. */
bool isImageFileName(const std::filesystem::path &path);

/* Saves the image to `path` as encodePng or encodeBmp, by the path's extension (.png or .bmp, in
 * any case). Throws std::invalid_argument for another extension and std::runtime_error if the file
 * cannot be written. A path from the command line is std::filesystem::path(argument) (the system's
 * narrow encoding); one that is UTF-8 text, std::filesystem::u8path. */
void saveImage(const Image &image, const std::filesystem::path &path,
			   const DisplayOptions &display = {});

/* The image as 8-bit RGBA, row by row from the top left, the way a window or texture wants it: each
 * channel as encodeBmp writes it; alpha is 255. `out` is resized to 4 * width * height bytes. */
void toRgba8(const Image &image, std::vector<unsigned char> &out,
			 const DisplayOptions &display = {});

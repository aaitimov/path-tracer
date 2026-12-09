#pragma once
#include <cstddef>
#include <functional>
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

void encodeBmp(const Image &image, std::ostream &out);

/* The image as 8-bit RGBA, row by row from the top left, the way a window or texture wants it: each
 * channel clamped to [0, 1] and gamma encoded, exactly as encodeBmp does; alpha is 255. `out` is
 * resized to 4 * width * height bytes. */
void toRgba8(const Image &image, std::vector<unsigned char> &out);

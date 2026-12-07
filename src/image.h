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

	unsigned width() const;

	unsigned height() const;

	void forEach(std::function<void(unsigned, unsigned)> callback) const;
};

void encodeBmp(const Image &image, std::ostream &out);

#include "color.h"
#include <iostream>

Color::Color() : r(0), b(0), g(0)
{
}

Color::Color(float red, float green, float blue) : r(red), g(green), b(blue)
{
}

Color::Color(const Color &other)
{
	r = other.r;
	g = other.g;
	b = other.b;
}

Color Color::operator+(const Color &other) const
{
	return Color(r + other.r, g + other.g, b + other.b);
}

Color Color::operator*(const Color &other) const
{
	return Color(r * other.r, g * other.g, b * other.b);
}

Color Color::operator*(float d) const
{
	return Color(r * d, g * d, b * d);
}

Color Color::operator/(float d) const
{
	return Color(r / d, g / d, b / d);
}

namespace
{
// Clamps to [0, 1]. A NaN (which compares false with everything) maps to 0.
float clamp01(float v)
{
	return !(v > 0.f) ? 0.f : (v > 1.f ? 1.f : v);
}
} // namespace

void Color::clamp()
{
	r = clamp01(r);
	g = clamp01(g);
	b = clamp01(b);
}

bool Color::isBlack() const
{
	return r == 0 && g == 0 && b == 0;
}

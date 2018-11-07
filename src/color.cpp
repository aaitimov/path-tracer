#include "color.h"
#include <iostream>

Color::Color() : r(0), b(0), g(0) {}

Color::Color(double red, double green, double blue) : r(red), g(green), b(blue) {}

Color::Color(const Color& other) {
	r = other.r;
	g = other.g;
	b = other.b;
}

Color Color::operator+(const Color& other) const {
	return Color(r + other.r, g + other.g, b + other.b);
}

Color Color::operator*(const Color& other) const {
	return Color(r * other.r, g *other.g, b * other.b);
}

Color Color::operator*(double d) const {
	return Color(r * d, g * d, b * d);
}

Color Color::operator/(double d) const {
	return Color(r / d, g / d, b / d);
}

void Color::clamp() {
	r = r < 0 ? 0 : r > 1 ? 1 : r;
	g = g < 0 ? 0 : g > 1 ? 1 : g;
	b = b < 0 ? 0 : b > 1 ? 1 : b;
}

double Color::getLuminance() const {
	return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

bool Color::isZero() const {
	return r == 0 && g == 0 && b == 0;
}
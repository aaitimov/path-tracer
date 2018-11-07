#pragma once

struct Color
{
	double r;
	double g;
	double b;

	Color();

	Color(double red, double green, double blue);

	Color(const Color &other);

	Color operator+(const Color &other) const;

	Color &operator+=(const Color &other);

	Color operator*(const Color &other) const;

	Color operator*(double d) const;

	Color operator/(double d) const;

	double getLuminance() const;

	bool isZero() const;

	void clamp();
};
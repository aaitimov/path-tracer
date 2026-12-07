#pragma once

struct Color
{
	float r;
	float g;
	float b;

	Color() : r(0), g(0), b(0) {}

	Color(float red, float green, float blue) : r(red), g(green), b(blue) {}

	Color(const Color &other) = default;

	Color &operator=(const Color &other) = default;

	Color operator+(const Color &other) const
	{
		return Color(r + other.r, g + other.g, b + other.b);
	}

	Color &operator+=(const Color &other);

	Color operator*(const Color &other) const
	{
		return Color(r * other.r, g * other.g, b * other.b);
	}

	Color operator*(float d) const
	{
		return Color(r * d, g * d, b * d);
	}

	Color operator/(float d) const
	{
		return Color(r / d, g / d, b / d);
	}

	bool isBlack() const
	{
		return r == 0 && g == 0 && b == 0;
	}

	void clamp();
};

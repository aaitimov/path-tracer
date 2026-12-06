#pragma once

struct Color
{
	float r;
	float g;
	float b;

	Color();

	Color(float red, float green, float blue);

	Color(const Color &other);

	Color operator+(const Color &other) const;

	Color &operator+=(const Color &other);

	Color operator*(const Color &other) const;

	Color operator*(float d) const;

	Color operator/(float d) const;

	float getLuminance() const;

	bool isBlack() const;

	void clamp();
};

#include <doctest/doctest.h>
#include <string>
#include <sstream>
#include <cmath>

#include <atomic>
#include <memory>
#include <vector>

#include "image.h"

TEST_CASE("Image::forEach visits every pixel exactly once, whatever the size")
{
	const unsigned sizes[][2] = {{1, 1}, {1, 5}, {7, 1}, {3, 7}, {64, 33}, {100, 2}, {5, 301}};
	for (const auto &size : sizes)
	{
		const unsigned width = size[0], height = size[1];
		CAPTURE(width);
		CAPTURE(height);
		Image image(width, height);
		std::vector<std::atomic<int>> visits(static_cast<std::size_t>(width) * height);
		image.forEach([&](unsigned x, unsigned y) {
			REQUIRE_MESSAGE(x < width, "x out of range");
			REQUIRE_MESSAGE(y < height, "y out of range");
			visits[static_cast<std::size_t>(y) * width + x]++;
		});
		for (const auto &count : visits)
		{
			CHECK(count.load() == 1);
		}
	}
}

TEST_CASE("a copied Image is independent of the original")
{
	// Image used to own a raw array with no copy rules, so a copy shared it and freed it twice.
	Image original(4, 3);
	original.set(2, 1, Color(0.25f, 0.5f, 0.75f));
	{
		Image copy = original;
		CHECK(copy.width() == 4);
		CHECK(copy.height() == 3);
		CHECK(copy.at(2, 1).g == 0.5f);
		copy.set(2, 1, Color(1.f, 1.f, 1.f));
		CHECK(original.at(2, 1).g == 0.5f); // not shared
	}
	CHECK(original.at(2, 1).b == 0.75f); // still alive after the copy is gone

	Image assigned(1, 1);
	assigned = original;
	CHECK(assigned.width() == 4);
	CHECK(assigned.at(2, 1).r == 0.25f);
}

TEST_CASE("toRgba8 gives gamma-encoded, clamped bytes from the top row down")
{
	Image image(2, 2);
	image.set(0, 0, Color(1.f, 0.f, 0.f));	  // top left: red
	image.set(1, 0, Color(0.5f, 0.5f, 0.5f)); // top right: mid grey (0.5^(1/2.2) * 255 = 186)
	image.set(0, 1, Color(2.f, -1.f, std::nanf(""))); // bottom left: out of range
	image.set(1, 1, Color(0.f, 0.f, 1.f));			  // bottom right: blue
	std::vector<unsigned char> rgba;
	toRgba8(image, rgba);
	REQUIRE(rgba.size() == 16);
	const unsigned char expected[16] = {255, 0, 0, 255, 186, 186, 186, 255,
										255, 0, 0, 255, 0,	 0,	  255, 255};
	for (int i = 0; i < 16; ++i)
	{
		CAPTURE(i);
		CHECK(rgba[i] == expected[i]);
	}
}

TEST_CASE("toRgba8 and encodeBmp agree on every pixel")
{
	Image image(5, 3); // width 5: the BMP rows are padded
	for (unsigned y = 0; y < 3; ++y)
	{
		for (unsigned x = 0; x < 5; ++x)
		{
			image.set(x, y, Color(0.1f * x, 0.3f * y, 0.05f * (x + y)));
		}
	}
	std::ostringstream bmp;
	encodeBmp(image, bmp);
	const std::string bytes = bmp.str();
	std::vector<unsigned char> rgba;
	toRgba8(image, rgba);
	const unsigned rowSize = 3 * 5 + (4 - (3 * 5) % 4) % 4;
	for (unsigned y = 0; y < 3; ++y)
	{
		for (unsigned x = 0; x < 5; ++x)
		{
			const std::size_t at = 54 + (2 - y) * rowSize + 3 * x; // BMP rows are stored bottom-up
			const std::size_t i = 4 * (y * 5 + x);
			CAPTURE(x);
			CAPTURE(y);
			CHECK(static_cast<unsigned char>(bytes[at + 2]) == rgba[i]); // BMP stores B, G, R
			CHECK(static_cast<unsigned char>(bytes[at + 1]) == rgba[i + 1]);
			CHECK(static_cast<unsigned char>(bytes[at]) == rgba[i + 2]);
		}
	}
}

#include <doctest/doctest.h>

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
	original.setColor(2, 1, Color(0.25f, 0.5f, 0.75f));
	{
		Image copy = original;
		CHECK(copy.getWidth() == 4);
		CHECK(copy.getHeight() == 3);
		CHECK(copy.at(2, 1).g == 0.5f);
		copy.setColor(2, 1, Color(1.f, 1.f, 1.f));
		CHECK(original.at(2, 1).g == 0.5f); // not shared
	}
	CHECK(original.at(2, 1).b == 0.75f); // still alive after the copy is gone

	Image assigned(1, 1);
	assigned = original;
	CHECK(assigned.getWidth() == 4);
	CHECK(assigned.at(2, 1).r == 0.25f);
}

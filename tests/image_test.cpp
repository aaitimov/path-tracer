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

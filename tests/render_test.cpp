#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "cornell_box.h"
#include "random.h"
#include "renderer.h"

namespace
{
struct RegionMedian
{
	double r = 0, g = 0, b = 0;
	double luminance() const
	{
		return 0.2126 * r + 0.7152 * g + 0.0722 * b;
	}
};

double median(std::vector<double> values)
{
	std::nth_element(values.begin(), values.begin() + values.size() / 2, values.end());
	return values[values.size() / 2];
}

// Per-channel median over a region. Medians rather than means: with correct direct lighting a few
// firefly pixels at low sample counts would dominate a mean.
RegionMedian regionMedian(const Image &image, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
	std::vector<double> r, g, b;
	for (unsigned y = y0; y < y1; y++)
	{
		for (unsigned x = x0; x < x1; x++)
		{
			const Color &c = image.at(x, y);
			r.push_back(c.r);
			g.push_back(c.g);
			b.push_back(c.b);
		}
	}
	RegionMedian m;
	m.r = median(r);
	m.g = median(g);
	m.b = median(b);
	return m;
}

const unsigned size = 32;
const unsigned samples = 16;

// Renders once and shares the result: doctest re-runs a test body for every subcase.
const Image &smallCornellBoxRender()
{
	static std::unique_ptr<Renderer> renderer = [] {
		Random::seed(1234);
		auto scene = std::make_unique<Scene>();
		buildCornellBox(*scene);
		auto r = std::make_unique<Renderer>(cornellBoxCamera(size, size), std::move(scene));
		r->render(samples);
		return r;
	}();
	return renderer->getImage();
}
} // namespace

// Statistical regression test: renders a small Cornell box and checks region averages against
// bounds that are about 2x wider than the observed values. Medians are used because direct lighting
// at 16 spp produces bright firefly pixels that would dominate a mean. The renderer is multithreaded with a
// shared generator, so exact pixel values are not reproducible; once the RNG race is fixed
// (bug/threaded-rng-race) this can become an exact golden-image comparison.
TEST_CASE("Cornell box render has the expected overall appearance")
{
	const Image &img = smallCornellBoxRender();

	SUBCASE("overall brightness")
	{
		RegionMedian all = regionMedian(img, 0, 0, size, size);
		CHECK(all.luminance() > 0.04);
		CHECK(all.luminance() < 0.15);
	}

	SUBCASE("left wall is red")
	{
		RegionMedian left = regionMedian(img, 1, 8, 5, 24);
		CHECK(left.r > 0.08);
		CHECK(left.r < 0.4);
		CHECK(left.r > 10 * left.g);
		CHECK(left.r > 10 * left.b);
	}

	SUBCASE("right wall is green")
	{
		RegionMedian right = regionMedian(img, size - 5, 8, size - 1, 24);
		CHECK(right.g > 0.015);
		CHECK(right.g < 0.08);
		CHECK(right.g > 5 * right.r);
		CHECK(right.g > 5 * right.b);
	}

	SUBCASE("ceiling light is much brighter than the rest of the scene")
	{
		RegionMedian light = regionMedian(img, 13, 3, 19, 5);
		CHECK(light.luminance() > 2.0);
		CHECK(light.luminance() < 12.0);
	}

	SUBCASE("floor is dim and roughly neutral (tinted a little by the red wall)")
	{
		RegionMedian floor = regionMedian(img, 8, size - 6, 24, size - 1);
		CHECK(floor.luminance() > 0.03);
		CHECK(floor.luminance() < 0.2);
		CHECK(floor.r < 2.5 * floor.g);
		CHECK(floor.g < 2.5 * floor.r);
	}
}

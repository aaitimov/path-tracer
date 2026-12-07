#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

#include "color.h"
#include "image.h"
#include "material.h"
#include "objects.h"
#include "random.h"
#include "scene.h"

TEST_CASE("color arithmetic")
{
	Color a(0.1f, 0.2f, 0.3f);
	Color b(1.f, 2.f, 3.f);
	Color sum = a + b;
	CHECK(sum.r == doctest::Approx(1.1f));
	CHECK(sum.g == doctest::Approx(2.2f));
	CHECK(sum.b == doctest::Approx(3.3f));
	Color product = a * b;
	CHECK(product.g == doctest::Approx(0.4f));
	Color scaled = b * 2.f;
	CHECK(scaled.b == doctest::Approx(6.f));
	Color divided = b / 2.f;
	CHECK(divided.r == doctest::Approx(0.5f));
}

TEST_CASE("color clamp and isBlack")
{
	Color c(-1.f, 0.5f, 7.f);
	c.clamp();
	CHECK(c.r == doctest::Approx(0.f));
	CHECK(c.g == doctest::Approx(0.5f));
	CHECK(c.b == doctest::Approx(1.f));
	CHECK(Color(0.f, 0.f, 0.f).isBlack());
	CHECK_FALSE(Color(0.f, 0.f, 0.01f).isBlack());
}

TEST_CASE("material derives ks from kd and validates kd")
{
	Material m(Color(1.f, 1.f, 1.f), 0.25f, 1);
	CHECK(m.getKd() == doctest::Approx(0.25f));
	CHECK(m.getKs() == doctest::Approx(0.75f));
	CHECK_NOTHROW(Material(Color(1.f, 1.f, 1.f), 0.f, 1));
	CHECK_NOTHROW(Material(Color(1.f, 1.f, 1.f), 1.f, 1));
	CHECK_THROWS_AS(Material(Color(1.f, 1.f, 1.f), 1.5f, 1), std::invalid_argument);
	CHECK_THROWS_AS(Material(Color(1.f, 1.f, 1.f), -0.1f, 1), std::invalid_argument);
	CHECK_THROWS_AS(Material(Color(1.f, 1.f, 1.f), std::nanf(""), 1), std::invalid_argument);
}

TEST_CASE("seeding makes the random sequence repeatable")
{
	Random rng;
	Random::seed(42);
	float a1 = rng.nextFloat();
	int a2 = rng.nextInt(0, 1000);
	Random::seed(42);
	CHECK(rng.nextFloat() == a1);
	CHECK(rng.nextInt(0, 1000) == a2);
}

TEST_CASE("random values stay in range")
{
	Random rng;
	Random::seed(5);
	for (int i = 0; i < 1000; i++)
	{
		float f = rng.nextFloat(2.f, 3.f);
		CHECK(f >= 2.f);
		CHECK(f <= 3.f);
		int n = rng.nextInt(4, 9);
		CHECK(n >= 4);
		CHECK(n <= 9);
	}
}

TEST_CASE("BMP encoding: header, size, bottom-up BGR rows with gamma")
{
	Image image(4, 2);
	image.setColor(0, 0, Color(1.f, 1.f, 1.f));
	image.setColor(1, 0, Color(0.f, 0.f, 0.f));
	image.setColor(2, 0, Color(0.5f, 0.5f, 0.5f));
	image.setColor(0, 1, Color(1.f, 0.f, 0.f));
	image.setColor(1, 1, Color(0.f, 1.f, 0.f));
	image.setColor(2, 1, Color(0.f, 0.f, 1.f));

	std::ostringstream out(std::ios::binary);
	encodeBmp(image, out);
	const std::string bytes = out.str();

	// 14 byte file header + 40 byte info header + 4*2 pixels * 3 bytes (rows are multiples of 4 bytes).
	REQUIRE(bytes.size() == 14 + 40 + 24);
	CHECK(bytes[0] == 'B');
	CHECK(bytes[1] == 'M');
	CHECK(static_cast<unsigned char>(bytes[2]) == bytes.size());
	CHECK(static_cast<unsigned char>(bytes[3]) == 0);
	CHECK(static_cast<unsigned char>(bytes[4]) == 0);
	CHECK(static_cast<unsigned char>(bytes[5]) == 0);
	CHECK(static_cast<unsigned char>(bytes[10]) == 54);
	CHECK(static_cast<unsigned char>(bytes[18]) == 4);	// width
	CHECK(static_cast<unsigned char>(bytes[22]) == 2);	// height
	CHECK(static_cast<unsigned char>(bytes[28]) == 24); // bits per pixel

	auto px = [&](int row, int x, int channel) { return static_cast<unsigned char>(bytes[54 + row * 12 + x * 3 + channel]); };
	// Stored row 0 is image row y = 1 (bottom-up), channels are B, G, R.
	CHECK(px(0, 0, 0) == 0);
	CHECK(px(0, 0, 1) == 0);
	CHECK(px(0, 0, 2) == 255); // red
	CHECK(px(0, 1, 1) == 255); // green
	CHECK(px(0, 2, 0) == 255); // blue
	// Stored row 1 is image row y = 0.
	CHECK(px(1, 0, 0) == 255);
	CHECK(px(1, 0, 1) == 255);
	CHECK(px(1, 0, 2) == 255);								  // white
	CHECK(px(1, 1, 0) == 0);								  // black
	CHECK(px(1, 2, 1) == doctest::Approx(186).epsilon(0.01)); // 0.5 ^ (1/2.2) * 255
}

TEST_CASE("scene visibility: an occluder between two points blocks them")
{
	auto scene = std::make_unique<Scene>();
	const MaterialId m = scene->addMaterial(Material(Color(1.f, 1.f, 1.f), 1.f, 1));
	scene->addObject(TriangleMesh::Builder().addTriangle(Vec3f(-5.f, -5.f, 0.f), Vec3f(5.f, -5.f, 0.f), Vec3f(0.f, 5.f, 0.f), m).build());

	CHECK_FALSE(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(1.f, 0.2f, 1.f)));
	// Target in front of the occluder is visible.
	CHECK(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(1.f, 0.2f, -0.5f)));
}

TEST_CASE("scene intersection returns the nearest object")
{
	auto scene = std::make_unique<Scene>();
	const MaterialId m = scene->addMaterial(Material(Color(1.f, 1.f, 1.f), 1.f, 1));
	scene->addObject(TriangleMesh::Builder().addTriangle(Vec3f(-5.f, -5.f, 2.f), Vec3f(5.f, -5.f, 2.f), Vec3f(0.f, 5.f, 2.f), m).build());
	scene->addObject(TriangleMesh::Builder().addTriangle(Vec3f(-5.f, -5.f, 1.f), Vec3f(5.f, -5.f, 1.f), Vec3f(0.f, 5.f, 1.f), m).build());

	auto hit = scene->getIntersection(Ray(Vec3f(0.f, 0.f, -1.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(2.f));
	CHECK_FALSE(scene->getIntersection(Ray(Vec3f(0.f, 0.f, -1.f), Vec3f(0.f, 0.f, -1.f))).has_value());
}

namespace
{
// A large occluder in the z = 0 plane.
std::unique_ptr<Scene> sceneWithWallAtZeroPlane()
{
	auto scene = std::make_unique<Scene>();
	const MaterialId m = scene->addMaterial(Material(Color(1.f, 1.f, 1.f), 1.f, 1));
	scene->addObject(TriangleMesh::Builder().addTriangle(Vec3f(-50.f, -50.f, 0.f), Vec3f(50.f, -50.f, 0.f), Vec3f(0.f, 50.f, 0.f), m).build());
	return scene;
}
} // namespace

TEST_CASE("visibility does not depend on the x-component of the segment")
{
	auto scene = sceneWithWallAtZeroPlane();
	// Straight along z: direction.x == 0, so an x-based distance divides by zero.
	CHECK_FALSE(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(0.2f, 0.2f, 1.f)));
}

TEST_CASE("an occluder beyond the target does not block")
{
	auto scene = sceneWithWallAtZeroPlane();
	CHECK(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(0.2f, 0.2f, -0.5f)));
	CHECK(scene->isPointVisible(Vec3f(0.2f, 0.2f, 1.f), Vec3f(0.2f, 0.2f, 0.5f)));
}

TEST_CASE("a target lying on the occluder's surface is visible")
{
	// Light samples sit on a surface that may be coplanar with other geometry (a ceiling light).
	auto scene = sceneWithWallAtZeroPlane();
	CHECK(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(0.2f, 0.2f, 0.f)));
	CHECK(scene->isPointVisible(Vec3f(3.f, 4.f, -2.f), Vec3f(1.f, 1.f, 0.f)));
}

TEST_CASE("visibility is symmetric in direction of travel")
{
	auto scene = sceneWithWallAtZeroPlane();
	CHECK_FALSE(scene->isPointVisible(Vec3f(1.f, 2.f, 3.f), Vec3f(-4.f, -1.f, -2.f)));
	CHECK_FALSE(scene->isPointVisible(Vec3f(-4.f, -1.f, -2.f), Vec3f(1.f, 2.f, 3.f)));
	CHECK(scene->isPointVisible(Vec3f(1.f, 2.f, 3.f), Vec3f(-4.f, -1.f, 2.f)));
}

TEST_CASE("a shadow ray leaving a surface is not blocked by that surface")
{
	auto scene = sceneWithWallAtZeroPlane();
	// Start exactly on the wall (as the renderer does) and head away from it.
	CHECK(scene->isPointVisible(Vec3f(0.2f, 0.2f, 0.f), Vec3f(0.2f, 0.2f, 5.f)));
	CHECK(scene->isPointVisible(Vec3f(1.f, 1.f, 0.f), Vec3f(-3.f, 2.f, 4.f)));
}

TEST_CASE("an occluder behind the surface-start point is found, not hidden by the surface itself")
{
	const MaterialId m = 0; // the white material of sceneWithWallAtZeroPlane
	auto scene = sceneWithWallAtZeroPlane();
	// A second, higher wall at z = 2. The ray starts on the z = 0 wall, so the nearest hit may be that
	// wall itself; the occluder at z = 2 must still block.
	scene->addObject(TriangleMesh::Builder().addTriangle(Vec3f(-50.f, -50.f, 2.f), Vec3f(50.f, -50.f, 2.f), Vec3f(0.f, 50.f, 2.f), m).build());
	CHECK_FALSE(scene->isPointVisible(Vec3f(0.2f, 0.2f, 0.f), Vec3f(0.2f, 0.2f, 5.f)));
}

TEST_CASE("a thin occluder just short of the target still blocks")
{
	const MaterialId m = 0; // the white material of sceneWithWallAtZeroPlane
	auto scene = sceneWithWallAtZeroPlane();
	scene->addObject(TriangleMesh::Builder().addTriangle(Vec3f(-50.f, -50.f, -0.01f), Vec3f(50.f, -50.f, -0.01f), Vec3f(0.f, 50.f, -0.01f), m).build());
	// Target on the z = 0 wall; the slab at z = -0.01 is 1% of the way short of it and must block.
	CHECK_FALSE(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(0.2f, 0.2f, 0.f)));
}

TEST_CASE("BMP rows are padded to 4 bytes when width * 3 is not a multiple of 4")
{
	// Includes widths whose rows need no padding (4, 8) to catch over-padding, and one past 255 bytes.
	const unsigned widths[] = {1, 2, 3, 4, 5, 7, 8, 50, 101};
	for (unsigned width : widths)
	{
		const unsigned height = 2;
		Image image(width, height);
		for (unsigned y = 0; y < height; y++)
		{
			for (unsigned x = 0; x < width; x++)
			{
				// A distinct, gamma-safe value per pixel: 0 or 1 per channel.
				image.setColor(x, y, Color((x + y) % 2 ? 1.f : 0.f, x % 2 ? 1.f : 0.f, y % 2 ? 1.f : 0.f));
			}
		}

		std::ostringstream out(std::ios::binary);
		encodeBmp(image, out);
		const std::string bytes = out.str();

		const unsigned stride = (width * 3 + 3) / 4 * 4;
		CAPTURE(width);
		REQUIRE(bytes.size() == 54 + stride * height);
		const unsigned declaredSize = static_cast<unsigned char>(bytes[2]) | static_cast<unsigned char>(bytes[3]) << 8 | static_cast<unsigned char>(bytes[4]) << 16 | static_cast<unsigned>(static_cast<unsigned char>(bytes[5])) << 24;
		CHECK(declaredSize == bytes.size());

		auto at = [&](unsigned row, unsigned offset) { return static_cast<unsigned char>(bytes[54 + row * stride + offset]); };
		for (unsigned row = 0; row < height; row++)
		{
			const unsigned y = height - 1 - row; // rows are stored bottom-up
			for (unsigned x = 0; x < width; x++)
			{
				CHECK(at(row, x * 3 + 0) == (y % 2 ? 255 : 0));		  // blue
				CHECK(at(row, x * 3 + 1) == (x % 2 ? 255 : 0));		  // green
				CHECK(at(row, x * 3 + 2) == ((x + y) % 2 ? 255 : 0)); // red
			}
			for (unsigned pad = width * 3; pad < stride; pad++)
			{
				CHECK(at(row, pad) == 0);
			}
		}
	}
}

TEST_CASE("clamp maps NaN and out-of-range values into [0, 1]")
{
	Color c(std::nanf(""), -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity());
	c.clamp();
	CHECK(c.r == 0.f);
	CHECK(c.g == 0.f);
	CHECK(c.b == 1.f);
}

TEST_CASE("BMP bytes are rounded, not truncated, and NaN pixels are written as black")
{
	Image image(4, 1);
	image.setColor(0, 0, Color(0.999f, 0.999f, 0.999f));
	image.setColor(1, 0, Color(std::nanf(""), std::nanf(""), std::nanf("")));
	image.setColor(2, 0, Color(1.f, 1.f, 1.f));
	image.setColor(3, 0, Color(0.5f, 0.5f, 0.5f));

	std::ostringstream out(std::ios::binary);
	encodeBmp(image, out);
	const std::string bytes = out.str();
	auto px = [&](int x) { return static_cast<unsigned char>(bytes[54 + x * 3]); };
	CHECK(px(0) == 255); // 0.999^(1/2.2) * 255 = 254.88
	CHECK(px(1) == 0);
	CHECK(px(2) == 255);
	CHECK(px(3) == 186); // 0.5^(1/2.2) * 255 = 186.08
}

TEST_CASE("random floats from bits start at min and never reach max")
{
	const std::uint64_t allOnes = ~std::uint64_t(0);
	// The old nextFloat used std::uniform_real_distribution<float>, which may round up to exactly max.
	// A path tracer that tests `nextFloat() < ks` with ks = 1 then takes the wrong branch.
	CHECK(Random::floatFromBits(0, 0.f, 1.f) == 0.f);
	CHECK(Random::floatFromBits(allOnes, 0.f, 1.f) < 1.f);
	CHECK(Random::floatFromBits(allOnes, 0.f, 1.f) > 0.9999f);
	CHECK(Random::floatFromBits(0, 2.f, 5.f) == 2.f);
	CHECK(Random::floatFromBits(allOnes, 2.f, 5.f) < 5.f);
	CHECK(Random::floatFromBits(allOnes, 0.f, 1e9f) < 1e9f);
	CHECK(Random::floatFromBits(allOnes, -3.f, -1.f) < -1.f);
	// A range that cannot hold a smaller value still returns something inside [min, max].
	CHECK(Random::floatFromBits(allOnes, 1.f, 1.f) == 1.f);
}

TEST_CASE("nextFloat is uniform and never reaches 1")
{
	Random rng;
	Random::seed(5);
	double sum = 0;
	const int n = 200000;
	for (int i = 0; i < n; i++)
	{
		float v = rng.nextFloat();
		REQUIRE(v >= 0.f);
		REQUIRE(v < 1.f);
		sum += v;
	}
	CHECK(sum / n == doctest::Approx(0.5).epsilon(0.01));
}

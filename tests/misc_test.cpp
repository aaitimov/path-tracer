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
#include "test_random.h"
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

TEST_CASE("materials know their type and colour")
{
	const Material diffuse = Material::diffuse(Color(0.25f, 0.5f, 0.75f));
	CHECK(diffuse.type() == Material::Type::Standard);
	CHECK(diffuse.color().g == doctest::Approx(0.5f));
	const Material glass = Material::glass(Color(0.9f, 0.9f, 0.9f), 1.5f);
	CHECK(glass.type() == Material::Type::Glass);
	CHECK(glass.color().r == doctest::Approx(0.9f));
}

TEST_CASE("seeding makes the random sequence repeatable")
{
	rng::seed(42);
	float a1 = rng::nextFloat();
	int a2 = rng::nextInt(0, 1000);
	rng::seed(42);
	CHECK(rng::nextFloat() == a1);
	CHECK(rng::nextInt(0, 1000) == a2);
}

TEST_CASE("random values stay in range")
{
	rng::seed(5);
	for (int i = 0; i < 1000; i++)
	{
		float f = rng::nextFloat(2.f, 3.f);
		CHECK(f >= 2.f);
		CHECK(f <= 3.f);
		int n = rng::nextInt(4, 9);
		CHECK(n >= 4);
		CHECK(n <= 9);
	}
}

TEST_CASE("scene visibility: an occluder between two points blocks them")
{
	auto scene = std::make_unique<Scene>();
	const MaterialId m = scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	scene->addMesh({{Vec3f(-5.f, -5.f, 0.f), Vec3f(5.f, -5.f, 0.f), Vec3f(0.f, 5.f, 0.f), m}});

	CHECK_FALSE(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(1.f, 0.2f, 1.f)));
	// Target in front of the occluder is visible.
	CHECK(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(1.f, 0.2f, -0.5f)));
}

TEST_CASE("scene intersection returns the nearest object")
{
	auto scene = std::make_unique<Scene>();
	const MaterialId m = scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	scene->addMesh({{Vec3f(-5.f, -5.f, 2.f), Vec3f(5.f, -5.f, 2.f), Vec3f(0.f, 5.f, 2.f), m}});
	scene->addMesh({{Vec3f(-5.f, -5.f, 1.f), Vec3f(5.f, -5.f, 1.f), Vec3f(0.f, 5.f, 1.f), m}});

	auto hit = scene->intersect(Ray(Vec3f(0.f, 0.f, -1.f), Vec3f(0.f, 0.f, 1.f)));
	REQUIRE(hit.has_value());
	CHECK(hit->t == doctest::Approx(2.f));
	CHECK_FALSE(scene->intersect(Ray(Vec3f(0.f, 0.f, -1.f), Vec3f(0.f, 0.f, -1.f))).has_value());
}

namespace
{
// A large occluder in the z = 0 plane.
std::unique_ptr<Scene> sceneWithWallAtZeroPlane()
{
	auto scene = std::make_unique<Scene>();
	const MaterialId m = scene->addMaterial(Material::diffuse(Color(1.f, 1.f, 1.f)));
	scene->addMesh({{Vec3f(-50.f, -50.f, 0.f), Vec3f(50.f, -50.f, 0.f), Vec3f(0.f, 50.f, 0.f), m}});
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
	// A second, higher wall at z = 2. The ray starts on the z = 0 wall, so the nearest hit may be
	// that wall itself; the occluder at z = 2 must still block.
	scene->addMesh({{Vec3f(-50.f, -50.f, 2.f), Vec3f(50.f, -50.f, 2.f), Vec3f(0.f, 50.f, 2.f), m}});
	CHECK_FALSE(scene->isPointVisible(Vec3f(0.2f, 0.2f, 0.f), Vec3f(0.2f, 0.2f, 5.f)));
}

TEST_CASE("a thin occluder just short of the target still blocks")
{
	const MaterialId m = 0; // the white material of sceneWithWallAtZeroPlane
	auto scene = sceneWithWallAtZeroPlane();
	scene->addMesh(
		{{Vec3f(-50.f, -50.f, -0.01f), Vec3f(50.f, -50.f, -0.01f), Vec3f(0.f, 50.f, -0.01f), m}});
	// Target on the z = 0 wall; the slab at z = -0.01 is 1% of the way short of it and must block.
	CHECK_FALSE(scene->isPointVisible(Vec3f(0.2f, 0.2f, -1.f), Vec3f(0.2f, 0.2f, 0.f)));
}

TEST_CASE("clamp maps NaN and out-of-range values into [0, 1]")
{
	Color c(std::nanf(""), -std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::infinity());
	c.clamp();
	CHECK(c.r == 0.f);
	CHECK(c.g == 0.f);
	CHECK(c.b == 1.f);
}

TEST_CASE("displayed bytes are rounded, not truncated, and NaN pixels are black")
{
	Image image(4, 1);
	image.set(0, 0, Color(0.999f, 0.999f, 0.999f));
	image.set(1, 0, Color(std::nanf(""), std::nanf(""), std::nanf("")));
	image.set(2, 0, Color(1.f, 1.f, 1.f));
	image.set(3, 0, Color(0.5f, 0.5f, 0.5f));

	std::vector<unsigned char> rgba;
	toRgba8(image, rgba);
	auto px = [&](int x) { return rgba[4 * x]; };
	CHECK(px(0) == 255); // 0.999^(1/2.2) * 255 = 254.88
	CHECK(px(1) == 0);
	CHECK(px(2) == 255);
	CHECK(px(3) == 186); // 0.5^(1/2.2) * 255 = 186.08
}

TEST_CASE("random floats from bits start at min and never reach max")
{
	const std::uint64_t allOnes = ~std::uint64_t(0);
	// The old nextFloat used std::uniform_real_distribution<float>, which may round up to exactly
	// max. A caller that tests `nextFloat() < p` with p = 1 then takes the wrong branch.
	CHECK(rng::floatFromBits(0, 0.f, 1.f) == 0.f);
	CHECK(rng::floatFromBits(allOnes, 0.f, 1.f) < 1.f);
	CHECK(rng::floatFromBits(allOnes, 0.f, 1.f) > 0.9999f);
	CHECK(rng::floatFromBits(0, 2.f, 5.f) == 2.f);
	CHECK(rng::floatFromBits(allOnes, 2.f, 5.f) < 5.f);
	CHECK(rng::floatFromBits(allOnes, 0.f, 1e9f) < 1e9f);
	CHECK(rng::floatFromBits(allOnes, -3.f, -1.f) < -1.f);
	// A range that cannot hold a smaller value still returns something inside [min, max].
	CHECK(rng::floatFromBits(allOnes, 1.f, 1.f) == 1.f);
}

TEST_CASE("nextFloat is uniform and never reaches 1")
{
	rng::seed(5);
	double sum = 0;
	const int n = 200000;
	for (int i = 0; i < n; i++)
	{
		float v = rng::nextFloat();
		REQUIRE(v >= 0.f);
		REQUIRE(v < 1.f);
		sum += v;
	}
	CHECK(sum / n == doctest::Approx(0.5).epsilon(0.01));
}

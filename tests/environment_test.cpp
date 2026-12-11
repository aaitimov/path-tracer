#include <doctest/doctest.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
#include "environment.h"
#include "random.h"
#include "renderer.h"
#include "scene.h"
#include "test_hdr.h"

namespace
{
constexpr float kPi = 3.14159265358979323846f;

// A file in the temporary directory, deleted with this object.
struct TempFile
{
	std::filesystem::path path;

	TempFile(const std::string &name, const std::string &contents)
		: path(std::filesystem::temp_directory_path() /
			   ("pt_env_test_" + std::to_string(std::random_device()()) + "_" + name))
	{
		std::ofstream(path, std::ios::binary) << contents;
	}
	TempFile(const TempFile &) = delete;
	TempFile &operator=(const TempFile &) = delete;
	~TempFile()
	{
		std::error_code ignored;
		std::filesystem::remove(path, ignored);
	}
};

// A 4 x 2 map: the top row (looking up) 1, 2, 3 and 0.5 in red, the bottom row the same in blue.
Environment testMap()
{
	Environment map;
	map.width = 4;
	map.height = 2;
	map.texels = {1, 0, 0, 2, 0, 0, 3, 0, 0, 0.5f, 0, 0, 0, 0, 1, 0, 0, 2, 0, 0, 3, 0, 0, 0.5f};
	return map;
}

// The direction of the centre of texel (column, row) of a width x height map.
Vec3f texelDirection(float column, float row, float width, float height)
{
	const float longitude = ((column + 0.5f) / width - 0.5f) * 2.f * kPi;
	const float theta = (row + 0.5f) / height * kPi;
	return Vec3f(std::sin(theta) * std::sin(longitude), std::cos(theta),
				 -std::sin(theta) * std::cos(longitude));
}

// What a ray from the origin sees in a scene with nothing in it but the map (and the sky).
Color seen(const Environment &map, const Vec3f &direction, const Sky &sky = {})
{
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	// Something to build a tree over, small and far along +z, where no ray of these tests goes.
	scene->addMesh({Triangle(Point3f(-1.f, -1.f, 1000.f), Point3f(1.f, -1.f, 1000.f),
							 Point3f(0.f, 1.f, 1000.f), grey)});
	scene->setSky(sky);
	scene->setEnvironment(map);
	const Renderer renderer(
		Camera(Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 1.f), Vec3f(0.f, 1.f, 0.f), 60.0, 8, 8),
		std::move(scene));
	Rng rng(7, 0, 0, 0);
	return renderer.tracePath(Ray(Point3f(0.f, 0.f, 0.f), normalize(direction)), rng);
}
} // namespace

TEST_CASE("environment: a Radiance HDR file loads with its size and linear values, top row first")
{
	const TempFile file("sky.hdr", hdrFile(2, 2, {0.25f, 0.5f, 1, 2, 3, 0, 0, 0, 0, 1, 1, 1}));
	const Environment map = Environment::load(file.path.string());
	CHECK(map.width == 2);
	CHECK(map.height == 2);
	CHECK(map.intensity == 1.f);
	CHECK(map.rotation == 0.f);
	// RGBE keeps 8 bits of mantissa per texel, and readers decode a value to the middle of its
	// step: within 1/256 of the largest channel.
	const std::vector<float> expected = {0.25f, 0.5f, 1, 2, 3, 0, 0, 0, 0, 1, 1, 1};
	REQUIRE(map.texels.size() == expected.size());
	for (std::size_t i = 0; i < expected.size(); ++i)
	{
		CAPTURE(i);
		CHECK(std::abs(map.texels[i] - expected[i]) <= 3.f / 256.f);
	}
	CHECK(map.texels[6] == 0.f); // an all-zero texel stays black
}

TEST_CASE("environment: a file that is not a Radiance HDR is an error that says so")
{
	const TempFile text("sky.hdr", "not an image");
	CHECK_THROWS_WITH_AS(Environment::load(text.path.string()), doctest::Contains("Radiance HDR"),
						 std::runtime_error);
	CHECK_THROWS_AS(Environment::load("/no/such/file.hdr"), std::runtime_error);
}

TEST_CASE("environment: a ray that leaves the scene sees the map's texel in its direction")
{
	const Environment map = testMap();
	for (int row = 0; row < 2; ++row)
	{
		for (int column = 0; column < 4; ++column)
		{
			CAPTURE(row);
			CAPTURE(column);
			const Color c = seen(
				map, texelDirection(static_cast<float>(column), static_cast<float>(row), 4.f, 2.f));
			const float expected = map.texels[3 * (4 * row + column) + (row == 0 ? 0 : 2)];
			CHECK((row == 0 ? c.r : c.b) == doctest::Approx(expected).epsilon(1e-4));
			CHECK((row == 0 ? c.b : c.r) == doctest::Approx(0.f).epsilon(1e-4));
		}
	}
	// The middle of the map is towards -z, a quarter turn to the right is +x: straight ahead,
	// halfway between columns 1 and 2 (u = 0.5), and at the start of column 3 (u = 0.75), halfway
	// between rows. Straight up and straight down are the top and bottom rows.
	const Color ahead = seen(map, Vec3f(0.f, 0.f, -1.f));
	CHECK(ahead.r == doctest::Approx(0.5f * (2.f + 3.f) / 2.f).epsilon(1e-4));
	CHECK(ahead.b == doctest::Approx(0.5f * (2.f + 3.f) / 2.f).epsilon(1e-4));
	const Color right = seen(map, Vec3f(1.f, 0.f, 0.f));
	CHECK(right.r == doctest::Approx(0.5f * (3.f + 0.5f) / 2.f).epsilon(1e-4));
	CHECK(seen(map, Vec3f(0.f, 1.f, 0.f)).b == doctest::Approx(0.f).epsilon(1e-4));
	CHECK(seen(map, Vec3f(0.f, -1.f, 0.f)).r == doctest::Approx(0.f).epsilon(1e-4));
}

TEST_CASE("environment: intensity scales the map and rotation turns it to the left")
{
	Environment map = testMap();
	map.intensity = 2.f;
	const Vec3f column1 = texelDirection(1.f, 0.f, 4.f, 2.f);
	CHECK(seen(map, column1).r == doctest::Approx(4.f).epsilon(1e-4));
	// Turned a quarter (one column) to the left, column 2 comes to where column 1 was.
	map.rotation = 90.f;
	CHECK(seen(map, column1).r == doctest::Approx(6.f).epsilon(1e-4));
	map.rotation = -90.f;
	CHECK(seen(map, column1).r == doctest::Approx(2.f).epsilon(1e-4));
}

TEST_CASE("environment: it replaces the gradient sky")
{
	const Sky sky{Color(9.f, 9.f, 9.f), Color(9.f, 9.f, 9.f)};
	const Vec3f direction = texelDirection(0.f, 0.f, 4.f, 2.f);
	CHECK(seen(Environment(), direction, sky).r == doctest::Approx(9.f)); // no map: the sky
	CHECK(seen(testMap(), direction, sky).r == doctest::Approx(1.f).epsilon(1e-4));
}

TEST_CASE("environment: the command line's options load a map and set its intensity and rotation")
{
	const TempFile file("sky.hdr", hdrFile(2, 1, {1, 1, 1, 2, 2, 2}));
	Scene scene;
	applyEnvironmentOptions(scene, {}); // nothing given: nothing changes
	CHECK(scene.environment().empty());
	CHECK_THROWS_WITH_AS(applyEnvironmentOptions(scene, {"", 2.f, std::nullopt}),
						 doctest::Contains("need an environment map"), std::runtime_error);
	applyEnvironmentOptions(scene, {file.path.string(), 3.f, 45.f});
	CHECK(scene.environment().width == 2);
	CHECK(scene.environment().intensity == 3.f);
	CHECK(scene.environment().rotation == 45.f);
	// Intensity alone keeps the map and its rotation.
	applyEnvironmentOptions(scene, {"", 0.5f, std::nullopt});
	CHECK(scene.environment().width == 2);
	CHECK(scene.environment().intensity == 0.5f);
	CHECK(scene.environment().rotation == 45.f);
	CHECK_THROWS_AS(applyEnvironmentOptions(scene, {"", -1.f, std::nullopt}), std::runtime_error);
	CHECK_THROWS_AS(applyEnvironmentOptions(scene, {"", std::nullopt, std::nanf("")}),
					std::runtime_error);
	CHECK_THROWS_AS(applyEnvironmentOptions(scene, {"", std::nullopt, 1e30f}), std::runtime_error);
	// A rejected option changes nothing.
	CHECK(scene.environment().intensity == 0.5f);
	CHECK(scene.environment().rotation == 45.f);
}

TEST_CASE("environment: a map whose texels do not match its size is rejected")
{
	Scene scene;
	Environment map = testMap();
	map.texels.pop_back();
	CHECK_THROWS_AS(scene.setEnvironment(map), std::invalid_argument);
	map = testMap();
	map.height = 0; // one size 0 and the other not
	map.texels.clear();
	CHECK_THROWS_AS(scene.setEnvironment(map), std::invalid_argument);
	map = testMap();
	map.rotation = std::numeric_limits<float>::infinity();
	CHECK_THROWS_AS(scene.setEnvironment(map), std::invalid_argument);
	CHECK(scene.environment().empty());
	scene.setEnvironment(testMap());
	CHECK(scene.environment().width == 4);
	scene.setEnvironment(Environment()); // empty: no map again
	CHECK(scene.environment().empty());
}

#include <doctest/doctest.h>

#include <cmath>
#include <stdexcept>

#include "camera.h"
#include "test_scenes.h"
#include "geometry.h"

namespace
{
constexpr unsigned kSize = 512;
// Pixel coordinates (as passed to generateRay) of the image centre and edges.
constexpr float kCentre = kSize / 2.f - 0.5f;
} // namespace

TEST_CASE("camera rays start at the camera position and are normalised")
{
	Camera camera = cornellBoxCamera(kSize, kSize);
	Ray ray = camera.generateRay(100.f, 200.f);
	CHECK(ray.origin.x == doctest::Approx(278.f));
	CHECK(ray.origin.y == doctest::Approx(273.f));
	CHECK(ray.origin.z == doctest::Approx(-800.f));
	CHECK(dot(ray.direction, ray.direction) == doctest::Approx(1.f).epsilon(1e-4));
}

TEST_CASE("the centre pixel looks straight at the target")
{
	Camera camera = cornellBoxCamera(kSize, kSize);
	Ray ray = camera.generateRay(kCentre, kCentre);
	CHECK(ray.direction.x == doctest::Approx(0.f).epsilon(1e-3));
	CHECK(ray.direction.y == doctest::Approx(0.f).epsilon(1e-3));
	CHECK(ray.direction.z == doctest::Approx(1.f).epsilon(1e-3));
}

TEST_CASE("image left looks towards +x and image top looks towards +y")
{
	Camera camera = cornellBoxCamera(kSize, kSize);
	CHECK(camera.generateRay(0.f, kCentre).direction.x > 0.f);
	CHECK(camera.generateRay(kSize - 1.f, kCentre).direction.x < 0.f);
	CHECK(camera.generateRay(kCentre, 0.f).direction.y > 0.f);
	CHECK(camera.generateRay(kCentre, kSize - 1.f).direction.y < 0.f);
}

TEST_CASE("the field of view matches the vertical fov at the top edge")
{
	Camera camera = cornellBoxCamera(kSize, kSize);
	// The top edge of the image is at y = -0.5 in pixel coordinates.
	Ray ray = camera.generateRay(kCentre, -0.5f);
	float expectedTan = std::tan(39.5f * 0.5f * 3.14159265f / 180.f);
	CHECK(ray.direction.y / ray.direction.z == doctest::Approx(expectedTan).epsilon(1e-3));
}

TEST_CASE("symmetric pixels give mirrored directions")
{
	Camera camera = cornellBoxCamera(kSize, kSize);
	Ray a = camera.generateRay(10.f, 20.f);
	Ray b = camera.generateRay(kSize - 1.f - 10.f, kSize - 1.f - 20.f);
	CHECK(a.direction.x == doctest::Approx(-b.direction.x).epsilon(1e-3));
	CHECK(a.direction.y == doctest::Approx(-b.direction.y).epsilon(1e-3));
	CHECK(a.direction.z == doctest::Approx(b.direction.z).epsilon(1e-3));
}

namespace
{
// Reference ray direction built straight from the pinhole camera definition.
Vec3f expectedDirection(const Vec3f &position, const Vec3f &target, const Vec3f &up,
						float fovDegrees, unsigned width, unsigned height, float px, float py)
{
	Vec3f look = normalize(target - position);
	Vec3f right = normalize(cross(look, up));
	Vec3f cameraUp = cross(right, look);
	float tanHalf = std::tan(fovDegrees * 0.5f * 3.14159265f / 180.f);
	float aspect = static_cast<float>(width) / height;
	float xs = (2.f * (px + 0.5f) / width - 1.f) * tanHalf * aspect;
	float ys = (1.f - 2.f * (py + 0.5f) / height) * tanHalf;
	return normalize(right * xs + cameraUp * ys + look);
}
} // namespace

TEST_CASE("camera rays match the pinhole model for arbitrary camera placements")
{
	struct Setup
	{
		Vec3f position, target;
	};
	const Setup setups[] = {
		{Vec3f(0.f, 0.f, 5.f), Vec3f(0.f, 0.f, 10.f)}, // looking away from the origin
		{Vec3f(0.f, 0.f, -5.f), Vec3f(0.f, 0.f, 0.f)},
		{Vec3f(3.f, 4.f, 5.f), Vec3f(0.f, 0.f, 0.f)},
		{Vec3f(-2.f, 1.f, -3.f), Vec3f(4.f, 2.f, 6.f)},
		{Vec3f(10.f, 10.f, 10.f), Vec3f(20.f, 5.f, 30.f)}, // far from the origin, looking away
	};
	const Vec3f up(0.f, 1.f, 0.f);
	const unsigned w = 64, h = 48;
	for (const Setup &s : setups)
	{
		Camera camera(s.position, s.target, up, 50.f, w, h);
		const float pixels[][2] = {{0.f, 0.f},
								   {w - 1.f, 0.f},
								   {0.f, h - 1.f},
								   {w - 1.f, h - 1.f},
								   {w / 2.f - 0.5f, h / 2.f - 0.5f},
								   {10.f, 30.f}};
		for (const auto &p : pixels)
		{
			Ray ray = camera.generateRay(p[0], p[1]);
			Vec3f expected = expectedDirection(s.position, s.target, up, 50.f, w, h, p[0], p[1]);
			CAPTURE(s.position.x);
			CAPTURE(s.position.z);
			CAPTURE(p[0]);
			CAPTURE(p[1]);
			CHECK(ray.direction.x == doctest::Approx(expected.x).epsilon(1e-3).scale(1.0));
			CHECK(ray.direction.y == doctest::Approx(expected.y).epsilon(1e-3).scale(1.0));
			CHECK(ray.direction.z == doctest::Approx(expected.z).epsilon(1e-3).scale(1.0));
		}
	}
}

TEST_CASE("camera rays match the pinhole model for other fields of view and aspect ratios")
{
	const Vec3f position(1.f, 2.f, 3.f), target(-4.f, 0.5f, 9.f), up(0.f, 1.f, 0.f);
	const struct
	{
		float fov;
		unsigned w, h;
	} configs[] = {{90.f, 30, 60}, {20.f, 100, 25}, {120.f, 17, 17}};
	for (const auto &c : configs)
	{
		Camera camera(position, target, up, c.fov, c.w, c.h);
		for (float px : {0.f, c.w / 2.f, c.w - 1.f})
		{
			for (float py : {0.f, c.h / 3.f, c.h - 1.f})
			{
				Ray ray = camera.generateRay(px, py);
				Vec3f expected = expectedDirection(position, target, up, c.fov, c.w, c.h, px, py);
				CHECK(ray.origin.x == doctest::Approx(position.x));
				CHECK(lengthSquared(ray.direction) == doctest::Approx(1.f).epsilon(1e-4));
				CHECK(dot(ray.direction, expected) == doctest::Approx(1.f).epsilon(1e-4));
			}
		}
	}
}

TEST_CASE("degenerate camera setups are rejected")
{
	const Vec3f up(0.f, 1.f, 0.f);
	CHECK_THROWS_AS(Camera(Vec3f(1.f, 1.f, 1.f), Vec3f(1.f, 1.f, 1.f), up, 40.f, 8, 8),
					std::invalid_argument);
	CHECK_THROWS_AS(Camera(Vec3f(0.f, 5.f, 0.f), Vec3f(0.f, 0.f, 0.f), up, 40.f, 8, 8),
					std::invalid_argument); // looking straight down
	CHECK_THROWS_AS(
		Camera(Vec3f(0.f, 0.f, 5.f), Vec3f(0.f, 0.f, 0.f), Vec3f(0.f, 0.f, 0.f), 40.f, 8, 8),
		std::invalid_argument);
	CHECK_NOTHROW(Camera(Vec3f(0.f, 5.f, 0.1f), Vec3f(0.f, 0.f, 0.f), up, 40.f, 8,
						 8)); // nearly vertical is fine
}

TEST_CASE("the coordinate system is right-handed, like OpenGL: looking down -z, image right is +x")
{
	// docs/conventions.md. A camera at +z looking at the origin looks down -z. With y up, the
	// right side of the image is then +x and the left side -x (a left-handed system, as in
	// Direct3D, has them the other way round).
	const Camera camera(Point3f(0.f, 0.f, 5.f), Point3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 40.f,
						kSize, kSize);
	const Ray toRight = camera.generateRay(kSize - 1.f, kCentre);
	const Ray toTop = camera.generateRay(kCentre, 0.f);
	CHECK(toRight.direction.x > 0.f);
	CHECK(toTop.direction.y > 0.f);
	CHECK(toRight.direction.z < 0.f); // looking down -z
	// Seen from the other side (looking down +z), the same world x points to the image's left.
	const Camera behind(Point3f(0.f, 0.f, -5.f), Point3f(0.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f), 40.f,
						kSize, kSize);
	CHECK(behind.generateRay(kSize - 1.f, kCentre).direction.x < 0.f);
}

#include <doctest/doctest.h>

#include <cmath>

#include "camera.h"
#include "cornell_box.h"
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

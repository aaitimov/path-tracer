#include <doctest/doctest.h>

#include <cmath>
#include <stdexcept>

#include "orbit_camera.h"
#include "test_scenes.h"

namespace
{
CameraSettings cornell()
{
	return loadSceneByName("cornell").camera;
}

// Where a world point lands on the image plane of `camera`, as (right, up) in units of the plane
// at distance 1 in front of the camera: positive right is towards the right of the image, positive
// up towards its top.
struct Screen
{
	float right, up;
};

Screen project(const OrbitCamera &orbit, const Point3f &point)
{
	const Camera camera = orbit.camera(64, 64);
	const Vec3f forward = camera.generateRay(31.5f, 31.5f).direction;
	const Vec3f right = glm::normalize(glm::cross(forward, Vec3f(0.f, 1.f, 0.f)));
	const Vec3f up = glm::cross(right, forward);
	const Vec3f toPoint = point - orbit.position();
	const float depth = glm::dot(toPoint, forward);
	return {glm::dot(toPoint, right) / depth, glm::dot(toPoint, up) / depth};
}
} // namespace

TEST_CASE("orbit camera: it starts where the scene's camera is")
{
	const CameraSettings settings = cornell();
	const OrbitCamera orbit(settings);
	CHECK(orbit.position().x == doctest::Approx(settings.position.x).epsilon(1e-4));
	CHECK(orbit.position().y == doctest::Approx(settings.position.y).epsilon(1e-4));
	CHECK(orbit.position().z == doctest::Approx(settings.position.z).epsilon(1e-4));
	CHECK(orbit.distance() == doctest::Approx(800.f));
	const Camera expected = settings.makeCamera(64, 48);
	const Camera actual = orbit.camera(64, 48);
	for (const Vec3f &pixel :
		 {Vec3f(0.f, 0.f, 0.f), Vec3f(31.5f, 23.5f, 0.f), Vec3f(63.f, 47.f, 0.f)})
	{
		const Vec3f a = expected.generateRay(pixel.x, pixel.y).direction;
		const Vec3f b = actual.generateRay(pixel.x, pixel.y).direction;
		CHECK(glm::length(a - b) < 1e-4f);
	}
}

TEST_CASE("orbit camera: dragging right turns the scene to the right")
{
	// Like a turntable: the near side of the scene goes right, the far side goes left. (A point
	// beside the target at its depth would not do as a probe: it hardly moves sideways at first, so
	// a wrong direction would pass.) The Cornell camera looks down +z, so "near" is -z.
	OrbitCamera orbit(cornell());
	const Point3f nearSide = orbit.target() + Vec3f(0.f, 0.f, -100.f);
	const Point3f farSide = orbit.target() + Vec3f(0.f, 0.f, 100.f);
	CHECK(project(orbit, nearSide).right == doctest::Approx(0.f).epsilon(1e-4));
	orbit.orbit(60.f, 0.f);
	CHECK(project(orbit, nearSide).right > 0.02f);
	CHECK(project(orbit, farSide).right < -0.02f);
	// It goes round the target: same distance, same height, target untouched.
	CHECK(orbit.distance() == doctest::Approx(800.f));
	CHECK(orbit.position().y == doctest::Approx(273.f).epsilon(1e-4));
	CHECK(glm::distance(orbit.position(), orbit.target()) == doctest::Approx(800.f).epsilon(1e-4));
	CHECK(orbit.target().x == doctest::Approx(278.f));
	CHECK(orbit.position().x > 278.f); // for this camera, the camera moves towards +x
}

TEST_CASE("orbit camera: dragging down turns the scene down")
{
	OrbitCamera orbit(cornell());
	const Point3f aboveCentre = orbit.target() + Vec3f(0.f, 100.f, 0.f);
	const Screen before = project(orbit, aboveCentre);
	orbit.orbit(0.f, 60.f);
	const Screen after = project(orbit, aboveCentre);
	CHECK(before.up > 0.f);
	CHECK(after.up < before.up);
	CHECK(orbit.position().y > 273.f); // the camera rose to look down on it
}

TEST_CASE("orbit camera: the pitch stops short of straight up and down")
{
	OrbitCamera orbit(cornell());
	orbit.orbit(0.f, 1e7f);
	CHECK_NOTHROW(orbit.camera(64, 64));
	const float rise = orbit.position().y - orbit.target().y;
	CHECK(rise == doctest::Approx(800.f * std::sin(1.553343f)).epsilon(1e-4));
	CHECK(rise < 800.f);
	orbit.orbit(0.f, -2e7f);
	CHECK_NOTHROW(orbit.camera(64, 64));
	CHECK(orbit.position().y - orbit.target().y < 0.f);
}

TEST_CASE("orbit camera: zoom moves along the view and stays within limits")
{
	OrbitCamera orbit(cornell());
	orbit.zoom(1.f);
	CHECK(orbit.distance() == doctest::Approx(720.f).epsilon(1e-4));
	orbit.zoom(-1.f);
	CHECK(orbit.distance() == doctest::Approx(800.f).epsilon(1e-4));
	orbit.zoom(1e6f);
	CHECK(orbit.distance() == doctest::Approx(8.f).epsilon(1e-4)); // 1% of the start
	orbit.zoom(-1e7f);
	CHECK(orbit.distance() == doctest::Approx(80000.f).epsilon(1e-4)); // 100 times the start
}

TEST_CASE("orbit camera: pan slides the camera and target so the scene follows the mouse")
{
	OrbitCamera orbit(cornell());
	const Point3f startPosition = orbit.position();
	const Point3f startTarget = orbit.target();
	// Dragging by the full image height moves the scene by the height of the view at the target:
	// 2 * tan(fov / 2) * distance.
	orbit.pan(0.f, 64.f, 64);
	const float expected = 2.f * std::tan(glm::radians(39.5f) * 0.5f) * 800.f;
	CHECK(orbit.target().y - startTarget.y ==
		  doctest::Approx(expected).epsilon(1e-3)); // dragged down: up
	CHECK(orbit.position().y - startPosition.y == doctest::Approx(expected).epsilon(1e-3));
	CHECK(orbit.distance() == doctest::Approx(800.f));

	// Dragging right: the camera's right is -x for this camera, so the camera moves towards +x.
	OrbitCamera sideways(cornell());
	sideways.pan(64.f, 0.f, 64);
	CHECK(sideways.target().x - startTarget.x == doctest::Approx(expected).epsilon(1e-3));
	CHECK(sideways.target().y == doctest::Approx(startTarget.y).epsilon(1e-4));
	CHECK(sideways.target().z == doctest::Approx(startTarget.z).epsilon(1e-4));
	sideways.pan(1.f, 1.f, 0); // no viewport: nothing happens, nothing divides by zero
}

TEST_CASE("orbit camera: reset returns to the start exactly")
{
	OrbitCamera orbit(cornell());
	const Point3f position = orbit.position();
	orbit.orbit(123.f, -45.f);
	orbit.pan(10.f, 20.f, 100);
	orbit.zoom(3.f);
	orbit.reset();
	CHECK(orbit.position() == position);
	CHECK(orbit.target() == Point3f(278.f, 273.f, 0.f));
	CHECK(orbit.distance() == 800.f);
}

TEST_CASE("orbit camera: a scene with z up orbits around the z axis")
{
	CameraSettings settings;
	settings.position = Point3f(0.f, -10.f, 3.f);
	settings.target = Point3f(0.f, 0.f, 0.f);
	settings.up = Vec3f(0.f, 0.f, 1.f);
	settings.fov = 50.f;
	OrbitCamera orbit(settings);
	const float height = orbit.position().z;
	orbit.orbit(200.f, 0.f); // yaw only: the height does not change
	CHECK(orbit.position().z == doctest::Approx(height).epsilon(1e-4));
	CHECK(orbit.distance() == doctest::Approx(glm::length(Vec3f(0.f, -10.f, 3.f))));
	CHECK(glm::distance(orbit.position(), orbit.target()) ==
		  doctest::Approx(orbit.distance()).epsilon(1e-4));
	CHECK(std::abs(orbit.position().x) > 1.f); // it did move around
}

TEST_CASE("orbit camera: impossible starting cameras are rejected")
{
	CameraSettings settings = cornell();
	settings.position = settings.target;
	CHECK_THROWS_AS(OrbitCamera{settings}, std::invalid_argument);
	settings = cornell();
	settings.up = Vec3f(0.f, 0.f, 0.f);
	CHECK_THROWS_AS(OrbitCamera{settings}, std::invalid_argument);
}

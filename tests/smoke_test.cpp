#include <doctest/doctest.h>

#include <glm/glm.hpp>

#include "geometry.h"

// Proves the test target links against pathtracer_core and that glm is available.
// Real coverage lands in test/unit-and-regression.
TEST_CASE("cross product of x and y axes is the z axis")
{
	Vec3f z = cross(Vec3f(1.f, 0.f, 0.f), Vec3f(0.f, 1.f, 0.f));
	CHECK(z.x == doctest::Approx(0.f));
	CHECK(z.y == doctest::Approx(0.f));
	CHECK(z.z == doctest::Approx(1.f));
}

TEST_CASE("glm is available")
{
	CHECK(glm::length(glm::vec3(3.f, 4.f, 0.f)) == doctest::Approx(5.f));
}

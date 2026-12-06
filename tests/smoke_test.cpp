#include <doctest/doctest.h>

#include <glm/glm.hpp>

#include "geometry.h"

// Proves the test target links against pathtracer_core and that glm is available.
// Real coverage lands in test/unit-and-regression.
TEST_CASE("cross product of (1,2,3) and (4,5,6) is (-3,6,-3)")
{
	Vec3f c = cross(Vec3f(1.f, 2.f, 3.f), Vec3f(4.f, 5.f, 6.f));
	CHECK(c.x == doctest::Approx(-3.f));
	CHECK(c.y == doctest::Approx(6.f));
	CHECK(c.z == doctest::Approx(-3.f));
}

TEST_CASE("glm is available")
{
	CHECK(glm::length(glm::vec3(3.f, 4.f, 0.f)) == doctest::Approx(5.f));
}

#include <doctest/doctest.h>

#include <cmath>

#include "geometry.h"

// These use only the Vec3f typedef and free functions so they keep passing when the type
// becomes glm::vec3 (chore/adopt-glm).

TEST_CASE("cross product of (1,2,3) and (4,5,6) is (-3,6,-3)")
{
	Vec3f c = cross(Vec3f(1.f, 2.f, 3.f), Vec3f(4.f, 5.f, 6.f));
	CHECK(c.x == doctest::Approx(-3.f));
	CHECK(c.y == doctest::Approx(6.f));
	CHECK(c.z == doctest::Approx(-3.f));
}

TEST_CASE("cross product is anti-commutative and orthogonal to its operands")
{
	Vec3f a(1.f, 2.f, 3.f), b(-2.f, 0.5f, 4.f);
	Vec3f ab = cross(a, b), ba = cross(b, a);
	CHECK(ab.x == doctest::Approx(-ba.x));
	CHECK(ab.y == doctest::Approx(-ba.y));
	CHECK(ab.z == doctest::Approx(-ba.z));
	CHECK(dot(ab, a) == doctest::Approx(0.f).epsilon(1e-4));
	CHECK(dot(ab, b) == doctest::Approx(0.f).epsilon(1e-4));
}

TEST_CASE("dot product and absDot")
{
	CHECK(dot(Vec3f(1.f, 2.f, 3.f), Vec3f(4.f, -5.f, 6.f)) == doctest::Approx(12.f));
	CHECK(absDot(Vec3f(1.f, 0.f, 0.f), Vec3f(-2.f, 0.f, 0.f)) == doctest::Approx(2.f));
}

TEST_CASE("normalize returns a unit vector in the same direction")
{
	Vec3f n = normalize(Vec3f(3.f, 0.f, 4.f));
	CHECK(n.x == doctest::Approx(0.6f));
	CHECK(n.y == doctest::Approx(0.f));
	CHECK(n.z == doctest::Approx(0.8f));
}

TEST_CASE("vector arithmetic")
{
	Vec3f a(1.f, 2.f, 3.f), b(4.f, 5.f, 6.f);
	Vec3f sum = a + b, diff = b - a, scaled = a * 2.f, divided = b / 2.f;
	CHECK(sum.z == doctest::Approx(9.f));
	CHECK(diff.x == doctest::Approx(3.f));
	CHECK(scaled.y == doctest::Approx(4.f));
	CHECK(divided.x == doctest::Approx(2.f));
}

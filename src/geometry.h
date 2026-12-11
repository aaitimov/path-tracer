#pragma once
#include <cmath>
// Zero-initialise glm vectors, matching the previous hand-written vector type. This must be
// defined before any glm header is included, so it lives here rather than in the build system.
#ifndef GLM_FORCE_CTOR_INIT
#define GLM_FORCE_CTOR_INIT
#endif
#include <glm/glm.hpp>

using Vec3f = glm::vec3;	// a direction, an offset or any other 3-vector
using TexCoord = glm::vec2; // texture coordinates (u, v) on a surface

// The same type under names that say what a value means. The compiler does not tell them apart;
// they are there so that a signature like Camera(Point3f position, ...) documents its arguments.
using Point3f = Vec3f;	// a position
using Normal3f = Vec3f; // a surface normal (unit length)

/* pi and 1/pi as doubles (M_PI and M_1_PI are POSIX, not standard C++). Expressions that mix them
 * with floats are evaluated in double, as before, so renders stay bit-identical. */
inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kInvPi = 0.31830988618379067154;

inline float absDot(const Vec3f &a, const Vec3f &b)
{
	return std::abs(glm::dot(a, b));
}

/* Squared length. Prefer this to length() when only comparing or dividing by r^2. */
inline float lengthSquared(const Vec3f &v)
{
	return glm::dot(v, v);
}

struct Ray
{
	Point3f origin;
	Vec3f direction;

	Ray() {}

	Ray(const Point3f &origin, const Vec3f &direction)
		: origin(origin), direction(glm::normalize(direction))
	{
	}

	/* For a direction that is already unit length: skips the normalisation (which would also
	 * change the last bit of the direction in some cases). */
	static Ray withUnitDirection(const Point3f &origin, const Vec3f &unitDirection)
	{
		Ray ray;
		ray.origin = origin;
		ray.direction = unitDirection;
		return ray;
	}
};

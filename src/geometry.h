#pragma once
#include <cmath>
// Zero-initialise glm vectors, matching the previous hand-written vector type. This must be
// defined before any glm header is included, so it lives here rather than in the build system.
#ifndef GLM_FORCE_CTOR_INIT
#define GLM_FORCE_CTOR_INIT
#endif
#include <glm/glm.hpp>

using Vec3f = glm::vec3;

/* pi and 1/pi as doubles (M_PI and M_1_PI are POSIX, not standard C++). Expressions that mix them with floats
 * are evaluated in double, as before, so renders stay bit-identical. */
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
	Vec3f origin;
	Vec3f direction;

	Ray() {}

	Ray(const Vec3f &origin, const Vec3f &direction)
		: origin(origin), direction(glm::normalize(direction)) {}
};

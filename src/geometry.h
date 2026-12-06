#pragma once
#include <cmath>
#include <glm/glm.hpp>

// glm::vec3 is value-initialised to zero because of GLM_FORCE_CTOR_INIT (set in CMake),
// matching the behaviour of the previous hand-written vector type.
using Vec3f = glm::vec3;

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

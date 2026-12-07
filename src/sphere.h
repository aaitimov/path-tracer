#pragma once
#include <optional>
#include "geometry.h"
#include "material.h"
#include "objects.h"

/* An analytic sphere. Rays that start inside hit its inner surface. */
class Sphere
{
private:
	Vec3f m_center;
	float m_radius;
	Material m_material;

public:
	/* Throws std::invalid_argument unless the radius is positive and finite. */
	Sphere(const Vec3f &center, float radius, const Material &material);

	/* The nearest hit with t > 0. The normal faces the ray. */
	std::optional<Intersection> getIntersection(const Ray &ray) const;

	/* True if the surface is crossed at some tMin < t < tMax. Stops at the first such crossing. */
	bool hasIntersection(const Ray &ray, float tMin, float tMax) const;

	const Material &getMaterial() const;
};

#include "sphere.h"
#include <cmath>
#include <stdexcept>

Sphere::Sphere(const Vec3f &center, float radius, const Material &material)
	: m_center(center), m_radius(radius), m_material(material)
{
	if (!(radius > 0.f) || !std::isfinite(radius))
	{
		throw std::invalid_argument("A sphere needs a positive, finite radius");
	}
}

namespace
{
/* Solves |origin + t * direction - center| = radius for a unit direction. False if the ray's line misses. */
bool sphereRoots(const Ray &ray, const Vec3f &center, float radius, float &t0, float &t1)
{
	const Vec3f oc = ray.origin - center;
	const float b = dot(oc, ray.direction);
	const float c = dot(oc, oc) - radius * radius;
	const float discriminant = b * b - c;
	if (!(discriminant >= 0.f))
	{
		return false;
	}
	const float root = std::sqrt(discriminant);
	t0 = -b - root;
	t1 = -b + root;
	return true;
}
} // namespace

std::optional<Intersection> Sphere::getIntersection(const Ray &ray) const
{
	float t0, t1;
	if (!sphereRoots(ray, m_center, m_radius, t0, t1))
	{
		return std::nullopt;
	}
	const float t = t0 > 0.f ? t0 : t1;
	if (!(t > 0.f))
	{
		return std::nullopt;
	}

	Vec3f normal = (ray.origin + ray.direction * t - m_center) / m_radius;
	// Face the incoming ray, as the triangles do (matters for rays that start inside).
	if (dot(normal, ray.direction) > 0.f)
	{
		normal = -normal;
	}
	return Intersection(t, m_material, normal);
}

bool Sphere::hasIntersection(const Ray &ray, float tMin, float tMax) const
{
	float t0, t1;
	if (!sphereRoots(ray, m_center, m_radius, t0, t1))
	{
		return false;
	}
	return (t0 > tMin && t0 < tMax) || (t1 > tMin && t1 < tMax);
}

const Material &Sphere::getMaterial() const
{
	return m_material;
}

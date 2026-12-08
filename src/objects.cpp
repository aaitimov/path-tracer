#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "objects.h"

Triangle::Triangle(const Point3f &a, const Point3f &b, const Point3f &c, MaterialId material)
	: m_a(a), m_material(material), m_e1(b - a), m_e2(c - a), m_normal(normalize(cross(m_e1, m_e2)))
{
}

const Normal3f &Triangle::normal() const
{
	return m_normal;
}

MaterialId Triangle::material() const
{
	return m_material;
}

float Triangle::area() const
{
	return glm::length(cross(m_e1, m_e2)) * 0.5f;
}

Aabb Triangle::bounds() const
{
	Aabb box;
	box.grow(m_a);
	box.grow(m_a + m_e1);
	box.grow(m_a + m_e2);
	// Pad for the edge tolerance of intersect() (relative to the triangle) and for the rounding
	// error of positions far from the origin.
	const float longestEdge = std::max(glm::length(m_e1), glm::length(m_e2));
	const Vec3f corner = glm::max(glm::abs(box.min), glm::abs(box.max));
	const float farthest = std::max(corner.x, std::max(corner.y, corner.z));
	const float padding = 1e-4f * (longestEdge + farthest);
	box.min -= Vec3f(padding);
	box.max += Vec3f(padding);
	return box;
}

Point3f Triangle::samplePoint(float u1, float u2, Normal3f &normal) const
{
	normal = m_normal;

	float r1 = u1, r2 = u2;
	if (r1 + r2 >= 1)
	{
		r1 = 1 - r1;
		r2 = 1 - r2;
	}

	return m_a + m_e1 * r1 + m_e2 * r2;
}

Sphere::Sphere(const Point3f &center, float radius, MaterialId material)
	: m_center(center), m_radius(radius), m_material(material)
{
	if (!(radius > 0.f) || !std::isfinite(radius))
	{
		throw std::invalid_argument("A sphere needs a positive, finite radius");
	}
}

Aabb Sphere::bounds() const
{
	const Vec3f magnitude = glm::abs(m_center);
	const float farthest = std::max(magnitude.x, std::max(magnitude.y, magnitude.z));
	const float padding = 1e-4f * (m_radius + farthest);
	Aabb box;
	box.grow(m_center - Vec3f(m_radius + padding));
	box.grow(m_center + Vec3f(m_radius + padding));
	return box;
}

MaterialId Sphere::material() const
{
	return m_material;
}

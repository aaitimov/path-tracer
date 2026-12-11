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

TriangleShading::TriangleShading(const std::array<Normal3f, 3> &normals,
								 const std::array<TexCoord, 3> &uvs)
	: m_uA(uvs[0].x), m_vA(uvs[0].y), m_uvB(uvs[1]), m_uvC(uvs[2])
{
	std::array<Normal3f, 3> unit;
	for (std::size_t i = 0; i < 3; ++i)
	{
		const float length = glm::length(normals[i]);
		if (!(length > 0.f && std::isfinite(length)))
		{
			throw std::invalid_argument("A vertex normal must be finite and not zero");
		}
		unit[i] = normals[i] / length;
		if (!std::isfinite(uvs[i].x) || !std::isfinite(uvs[i].y))
		{
			throw std::invalid_argument("Texture coordinates must be finite");
		}
	}
	m_normalA = unit[0];
	m_normalB = unit[1];
	m_normalC = unit[2];
}

TriangleShading TriangleShading::flat(const Triangle &triangle)
{
	// Directly, not through the checks: a triangle without area has no normal (NaN), which is
	// fine, as no ray hits it.
	TriangleShading shading;
	shading.m_normalA = shading.m_normalB = shading.m_normalC = triangle.normal();
	shading.m_uvB = TexCoord(1.f, 0.f);
	shading.m_uvC = TexCoord(0.f, 1.f);
	return shading;
}

Normal3f TriangleShading::normal(int vertex) const
{
	return vertex == 0 ? m_normalA : vertex == 1 ? m_normalB : m_normalC;
}

TexCoord TriangleShading::uv(int vertex) const
{
	return vertex == 0 ? TexCoord(m_uA, m_vA) : vertex == 1 ? m_uvB : m_uvC;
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

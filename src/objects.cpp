#include <iostream>
#include <limits>
#include "objects.h"
#include "random.h"

Triangle::Triangle(const Vec3 &a, const Vec3 &b, const Vec3 &c, const Material &material)
	: m_a(a), m_b(b), m_c(c), m_material(material)
{
	m_e1 = b - a;
	m_e2 = c - a;
	m_normal = normalize(cross(m_e1, m_e2));
}

/*
	Implementation of Möller-Trumbore intersection algorithm. For details, refer to the article 
	by Tomas Möller and Ben Trumbore, "Fast, Minimum Storage Ray/Triangle Intersection",
	1997.
*/
std::optional<Intersection> Triangle::getIntersection(const Ray &ray) const
{
	Vec3 p = cross(ray.direction, m_e2);
	float det = dot(m_e1, p);

	if (abs(det) < 0)
	{
		return std::nullopt;
	}

	Vec3 t = ray.origin - m_a;
	double u = dot(t, p) / det;

	if (u < 0 || u > 1)
	{
		return std::nullopt;
	}

	Vec3 q = cross(t, m_e1);
	double v = dot(ray.direction, q) / det;

	if (v < 0 || u + v > 1)
	{
		return std::nullopt;
	}
	double tRay = dot(m_e2, q) / det;
	if (tRay > 0)
	{
		return std::optional<Intersection>(Intersection(tRay, *this));
	}
	else
	{
		return std::nullopt;
	}
}

const Vec3 &Triangle::getNormal() const
{
	return m_normal;
}

const Material &Triangle::getMaterial() const
{
	return m_material;
}

double Triangle::area() const
{
	return cross(m_e1, m_e2).magnitude() * 0.5;
}

Vec3 Triangle::samplePoint() const
{
	Random r;
	double r1 = r.nextDouble(), r2 = r.nextDouble();
	if (r1 + r2 >= 1)
	{
		r1 = 1 - r1;
		r2 = 1 - r2;
	}

	return m_a + m_e1 * r1 + m_e2 * r2;
}

TriangleMesh::Builder &TriangleMesh::Builder::addTriangle(const Vec3 &v1, const Vec3 &v2, const Vec3 &v3, const Material &m)
{
	m_mesh->m_triangles.emplace_back(v1, v2, v3, m);
	return *this;
}

std::unique_ptr<TriangleMesh> TriangleMesh::Builder::build()
{
	return std::move(m_mesh);
}

std::optional<Intersection> TriangleMesh::getIntersection(const Ray &r) const
{
	std::optional<Intersection> firstHit;
	for (auto j = 0; j < m_triangles.size(); j++)
	{
		const Triangle &current = m_triangles[j];
		auto intersection = current.getIntersection(r);
		if (intersection.has_value() && (!firstHit.has_value() || (intersection->t > 0 && intersection->t < firstHit->t)))
		{
			firstHit.emplace(intersection->t, current);
		}
	}
	return firstHit;
}

const std::vector<Triangle> &TriangleMesh::triangles() const
{
	return m_triangles;
}

double TriangleMesh::area() const
{
	double area = 0;
	for (auto i = 0; i < m_triangles.size(); i++)
	{
		area += m_triangles[i].area();
	}
	return area;
}
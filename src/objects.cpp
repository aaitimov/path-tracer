#include <iostream>
#include <limits>
#include "objects.h"
#include "random.h"

Triangle::Triangle(Vec3 a, Vec3 b, Vec3 c, Material material)
	: m_a(a), m_b(b), m_c(c)
{
	m_e1 = b - a;
	m_e2 = c - a;
	m_normal = normalize(cross(m_e1, m_e2));
}

/*
	Implementation of M�ller�Trumbore intersection algorithm. For details, refer to the article 
	by Tomas M�ller and Ben Trumbore, "Fast, Minimum Storage Ray/Triangle Intersection",
	1997.
*/
bool Triangle::intersects(Ray &ray, double &tRay) const
{
	Vec3 p = cross(ray.direction, m_e2);
	float det = dot(m_e1, p);

	if (abs(det) < 0)
	{
		return false;
	}

	Vec3 t = ray.origin - m_a;
	double u = dot(t, p) / det;

	if (u < 0 || u > 1)
	{
		return false;
	}

	Vec3 q = cross(t, m_e1);
	double v = dot(ray.direction, q) / det;

	if (v < 0 || u + v > 1)
	{
		return false;
	}
	tRay = dot(m_e2, q) / det;
	return true;
}

const Vec3 &Triangle::getNormal() const
{
	return m_normal;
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

TriangleMesh::Builder &TriangleMesh::Builder::addTriangle(Vec3 v1, Vec3 v2, Vec3 v3, Material m)
{
	m_mesh->triangles.push_back(std::make_shared<Triangle>(v1, v2, v3, m));
	return *this;
}

std::unique_ptr<TriangleMesh> TriangleMesh::Builder::build()
{
	return std::move(m_mesh);
}

Intersection TriangleMesh::getIntersection(Ray &r) const
{
	double tmin = HUGE_VAL;
	Intersection firstHit = Intersection::none();
	for (int j = 0; j < m_triangles.size(); j++)
	{
		std::shared_ptr<Triangle> current = m_triangles[j];
		double t;
		if (current->intersects(r, t) && t < tmin)
		{
			tmin = t;
			firstHit.t = t;
			firstHit.surface = current;
		}
	}
	return firstHit;
}

const std::vector<std::shared_ptr<Triangle>> &TriangleMesh::triangles() const
{
	return m_triangles;
}

double TriangleMesh::area() const
{
	double area = 0;
	for (int i = 0; i < m_triangles.size(); i++)
	{
		area += m_triangles[i]->area();
	}
	return area;
}
#pragma once
#include <memory>
#include <optional>
#include "material.h"
#include "geometry.h"

struct Intersection;

class Triangle
{
private:
	Vec3 m_a;
	Vec3 m_b;
	Vec3 m_c;
	Vec3 m_normal;
	Vec3 m_e1;
	Vec3 m_e2;
	Material m_material;

public:
	Triangle(const Vec3 &a, const Vec3 &b, const Vec3 &c, const Material &material);

	std::optional<Intersection> getIntersection(const Ray &r) const;

	const Vec3 &getNormal() const;

	const Material &getMaterial() const;

	double area() const;

	Vec3 samplePoint() const;
};

struct Intersection
{
	double t;
	Triangle surface;
	int lightSourceID = -1;

	Intersection(double t, const Triangle &surface)
			: t(t), surface(surface) {}
};

class TriangleMesh
{
private:
	std::vector<Triangle> m_triangles;
	TriangleMesh() {}

public:
	class Builder;

	std::optional<Intersection> getIntersection(const Ray &r) const;

	const std::vector<Triangle> &triangles() const;

	double area() const;
};

class TriangleMesh::Builder
{
private:
	std::unique_ptr<TriangleMesh> m_mesh{new TriangleMesh};

public:
	TriangleMesh::Builder &addTriangle(const Vec3 &v1, const Vec3 &v2, const Vec3 &v3, const Material &m);

	std::unique_ptr<TriangleMesh> build();
};
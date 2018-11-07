#pragma once
#include <memory>
#include "material.h"
#include "light.h"
#include "geometry.h"

struct Intersection
{
	double t;
	std::shared_ptr<Triangle> surface;
	std::shared_ptr<LightSource> lightSource;

	Intersection(double t, std::shared_ptr<Triangle> surface, std::shared_ptr<LightSource> lightSource)
			: t(t), surface(surface), lightSource(lightSource) {}

	static Intersection none()
	{
		return Intersection(0, nullptr, nullptr);
	};
};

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
	Triangle(Vec3 a, Vec3 b, Vec3 c, Material material);

	bool intersects(Ray &r, double &t) const;

	const Vec3 &getNormal() const;

	double area() const;

	Vec3 samplePoint() const;
};

class TriangleMesh
{
private:
	std::vector<std::shared_ptr<Triangle>> m_triangles;
	TriangleMesh() {}

public:
	class Builder;

	Intersection getIntersection(Ray &r) const;

	const std::vector<std::shared_ptr<Triangle>> &triangles() const;

	double area() const;
};

class TriangleMesh::Builder
{
private:
	std::unique_ptr<TriangleMesh> m_mesh = std::make_unique<TriangleMesh>();

public:
	TriangleMesh::Builder &addTriangle(Vec3 v1, Vec3 v2, Vec3 v3, Material m);

	std::unique_ptr<TriangleMesh> build();
};
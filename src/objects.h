#pragma once
#include <memory>
#include <optional>
#include "material.h"
#include "light.h"
#include "geometry.h"

struct Intersection
{
	double t;
	Triangle surface;
	int lightSourceID = -1;

	Intersection(double t, const Triangle &surface)
		: t(t), surface(surface) {}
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

	std::optional<Intersection> getIntersection(Ray &r) const;

	const Vec3 &getNormal() const;

	double area() const;

	Vec3 samplePoint() const;
};

class TriangleMesh
{
  private:
	std::vector<Triangle> m_triangles;
	TriangleMesh() {}

  public:
	class Builder;

	std::optional<Intersection> getIntersection(Ray &r) const;

	const std::vector<Triangle> &triangles() const;

	double area() const;
};

class TriangleMesh::Builder
{
  private:
	std::unique_ptr<TriangleMesh> m_mesh = std::make_unique<TriangleMesh>();

  public:
	TriangleMesh::Builder &addTriangle(const Vec3 &v1, const Vec3 &v2, const Vec3 &v3, const Material &m);

	std::unique_ptr<TriangleMesh> build();
};
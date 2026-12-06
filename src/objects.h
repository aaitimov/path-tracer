#pragma once
#include <memory>
#include <optional>
#include <vector>
#include "material.h"
#include "geometry.h"

struct Intersection;

class Shape
{
public:
	virtual ~Shape() = default;

private:
	virtual float area() const = 0;

	virtual Vec3f normal(const Vec3f point) const = 0;
};

class Triangle
{
private:
	Vec3f m_a;
	Vec3f m_b;
	Vec3f m_c;
	Vec3f m_normal;
	Vec3f m_e1;
	Vec3f m_e2;
	Material m_material;

public:
	Triangle(const Vec3f &a, const Vec3f &b, const Vec3f &c, const Material &material);

	std::optional<Intersection> getIntersection(const Ray &r) const;

	const Vec3f &getNormal() const;

	const Material &getMaterial() const;

	float area() const;

	Vec3f samplePoint(Vec3f &normal) const;
};

struct Intersection
{
	float t;
	Triangle object;
	Vec3f normal;
	Color emission;

	Intersection(float t, const Triangle &object, const Vec3f &normal)
		: t(t), object(object), normal(normal)
	{
	}
};

class TriangleMesh
{
private:
	std::vector<Triangle> m_triangles;
	TriangleMesh()
	{
	}

public:
	class Builder;

	std::optional<Intersection> getIntersection(const Ray &r) const;
	/* True if any triangle is hit with tMin < t < tMax. Stops at the first such hit. */
	bool hasIntersection(const Ray &r, float tMin, float tMax) const;

	Vec3f samplePoint(Vec3f &normal) const;

	float area() const;
};

class TriangleMesh::Builder
{
private:
	std::unique_ptr<TriangleMesh> m_mesh{new TriangleMesh};

public:
	TriangleMesh::Builder &addTriangle(const Vec3f &v1, const Vec3f &v2, const Vec3f &v3, const Material &m);

	std::unique_ptr<TriangleMesh> build();
};

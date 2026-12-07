#pragma once
#include <memory>
#include <optional>
#include <vector>
#include "material.h"
#include "geometry.h"

struct Intersection;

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
	/* The material of the surface that was hit. Points into the scene, so it is valid only while the scene
	 * is neither modified nor destroyed (a render only reads it). */
	const Material *material;
	Vec3f normal;
	Color emission;

	Intersection(float t, const Material &material, const Vec3f &normal)
		: t(t), material(&material), normal(normal)
	{
	}
};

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

class TriangleMesh
{
private:
	std::vector<Triangle> m_triangles;
	float m_area = 0.f; // sum of the triangle areas, kept up to date by the builder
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

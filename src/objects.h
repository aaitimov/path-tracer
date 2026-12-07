#pragma once
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>
#include "material.h"
#include "geometry.h"

struct Intersection;

/* Aligned to 16 bytes (80 bytes in all). Without it a triangle is 76 bytes, so consecutive triangles straddle
 * cache lines unevenly and the render was about 10% slower (scripts/bench.sh, M1). Re-measure before changing the layout. */
class alignas(16) Triangle
{
private:
	Vec3f m_a;
	Vec3f m_b;
	Vec3f m_c;
	Vec3f m_normal;
	Vec3f m_e1;
	Vec3f m_e2;
	MaterialId m_material;

public:
	Triangle(const Vec3f &a, const Vec3f &b, const Vec3f &c, MaterialId material);

	std::optional<Intersection> intersect(const Ray &r) const;

	const Vec3f &getNormal() const;

	MaterialId getMaterial() const;

	float area() const;

	Vec3f samplePoint(Vec3f &normal) const;
};

struct Intersection
{
	float t;
	/* The material of the surface that was hit: an index into the table of the scene that was queried
	 * (Scene::material). */
	MaterialId material;
	Vec3f normal;
	Color emission;

	Intersection(float t, MaterialId material, const Vec3f &normal)
		: t(t), material(material), normal(normal)
	{
	}
};

/* An analytic sphere. Rays that start inside hit its inner surface. */
class Sphere
{
private:
	Vec3f m_center;
	float m_radius;
	MaterialId m_material;

public:
	/* Throws std::invalid_argument unless the radius is positive and finite. */
	Sphere(const Vec3f &center, float radius, MaterialId material);

	/* The nearest hit with t > 0. The normal faces the ray. */
	std::optional<Intersection> intersect(const Ray &ray) const;

	/* Shadow-ray query: true if the surface is crossed at some tMin < t < tMax. Stops at the first such
	 * crossing instead of looking for the nearest. */
	bool occluded(const Ray &ray, float tMin, float tMax) const;

	MaterialId getMaterial() const;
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

	/* The nearest hit, or nullopt. */
	std::optional<Intersection> intersect(const Ray &r) const;

	/* Shadow-ray query: true if any triangle is hit with tMin < t < tMax. Stops at the first such hit. */
	bool occluded(const Ray &r, float tMin, float tMax) const;

	Vec3f samplePoint(Vec3f &normal) const;

	float area() const;

	/* True if every triangle's material id is valid for a material table with `materialCount` entries,
	 * i.e. smaller than `materialCount`. */
	bool allMaterialIdsValid(std::size_t materialCount) const;
};

class TriangleMesh::Builder
{
private:
	std::unique_ptr<TriangleMesh> m_mesh{new TriangleMesh};

public:
	TriangleMesh::Builder &addTriangle(const Vec3f &v1, const Vec3f &v2, const Vec3f &v3, MaterialId material);

	std::unique_ptr<TriangleMesh> build();
};

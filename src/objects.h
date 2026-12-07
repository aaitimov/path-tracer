#pragma once
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>
#include "bvh.h"
#include "material.h"
#include "geometry.h"

struct Intersection;
class Light;

/* Aligned to 16 bytes (80 bytes in all). Without it a triangle is 76 bytes, so consecutive
 * triangles straddle cache lines unevenly and the render was about 10% slower (scripts/bench.sh,
 * M1). Re-measure before changing the layout. */
class alignas(16) Triangle
{
private:
	Point3f m_a;
	Point3f m_b;
	Point3f m_c;
	Normal3f m_normal;
	Vec3f m_e1;
	Vec3f m_e2;
	MaterialId m_material;

public:
	Triangle(const Point3f &a, const Point3f &b, const Point3f &c, MaterialId material);

	std::optional<Intersection> intersect(const Ray &r) const;

	const Normal3f &normal() const;

	MaterialId material() const;

	float area() const;

	Point3f samplePoint(Normal3f &normal) const;

	/* The triangle's bounding box, grown enough to contain every point intersect() can report as
	 * a hit (it accepts rays that pass a hair outside an edge). */
	Aabb bounds() const;
};

struct Intersection
{
	float t;
	/* The material of the surface that was hit: an index into the table of the scene that was
	 * queried (Scene::material). */
	MaterialId material;
	Normal3f normal;
	Color emission;
	/* True if the ray hit the side of the surface that its winding normal faces. `normal` above
	 * always faces the ray, whichever side that is. */
	bool frontFace = true;
	/* The light that was hit, if it emits towards the ray (set by Light::intersect). */
	const Light *light = nullptr;

	Intersection(float t, MaterialId material, const Normal3f &normal)
		: t(t), material(material), normal(normal)
	{
	}
};

/* An analytic sphere. Rays that start inside hit its inner surface. */
class Sphere
{
private:
	Point3f m_center;
	float m_radius;
	MaterialId m_material;

public:
	/* Throws std::invalid_argument unless the radius is positive and finite. */
	Sphere(const Point3f &center, float radius, MaterialId material);

	/* The nearest hit with t > 0. The normal faces the ray. */
	std::optional<Intersection> intersect(const Ray &ray) const;

	/* Shadow-ray query: true if the surface is crossed at some tMin < t < tMax. Stops at the first
	 * such crossing instead of looking for the nearest. */
	bool occluded(const Ray &ray, float tMin, float tMax) const;

	MaterialId material() const;
};

class TriangleMesh
{
private:
	std::vector<Triangle> m_triangles;
	Bvh m_bvh;			// over m_triangles, built once by the builder
	float m_area = 0.f; // sum of the triangle areas, kept up to date by the builder
	std::vector<float> m_cumulativeArea; // m_cumulativeArea[i]: areas of triangles 0..i added up
	TriangleMesh() {}

public:
	class Builder;

	/* The nearest hit, or nullopt. */
	std::optional<Intersection> intersect(const Ray &r) const;

	/* Shadow-ray query: true if any triangle is hit with tMin < t < tMax. Stops at the first such
	 * hit. */
	bool occluded(const Ray &r, float tMin, float tMax) const;

	Point3f samplePoint(Normal3f &normal) const;

	float area() const;

	/* True if every triangle's material id is valid for a material table with `materialCount`
	 * entries, i.e. smaller than `materialCount`. */
	bool allMaterialIdsValid(std::size_t materialCount) const;
};

class TriangleMesh::Builder
{
private:
	std::unique_ptr<TriangleMesh> m_mesh{new TriangleMesh};

public:
	TriangleMesh::Builder &addTriangle(const Point3f &v1, const Point3f &v2, const Point3f &v3,
									   MaterialId material);

	std::unique_ptr<TriangleMesh> build();
};

#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include "bvh.h" // Aabb
#include "material.h"
#include "geometry.h"

struct Intersection;

/* The layout is TriangleData in shaders/scene.slang (checked in src/shaders.cpp): 64 bytes, aligned
 * to 16, so a triangle never straddles a cache line unevenly (at 76 bytes, unaligned, the render
 * was about 10% slower; scripts/bench.sh, M1). The vertices b and c are a + e1 and a + e2. */
class alignas(16) Triangle
{
private:
	friend struct ShaderLayout;
	Point3f m_a;
	MaterialId m_material;
	Vec3f m_e1;
	float m_pad1 = 0.f;
	Vec3f m_e2;
	float m_pad2 = 0.f;
	Normal3f m_normal;
	float m_pad3 = 0.f;

public:
	Triangle(const Point3f &a, const Point3f &b, const Point3f &c, MaterialId material);

	std::optional<Intersection> intersect(const Ray &r) const;

	const Normal3f &normal() const;

	MaterialId material() const;

	float area() const;

	/* A point of the triangle, uniformly distributed by area for u1 and u2 uniform in [0, 1), and
	 * the triangle's normal. */
	Point3f samplePoint(float u1, float u2, Normal3f &normal) const;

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
	// Black unless the surface hit emits towards the ray (set by Scene::intersect).
	Color emission;
	bool frontFace = true;

	Intersection(float t, MaterialId material, const Normal3f &normal)
		: t(t), material(material), normal(normal)
	{
	}
};

/* An analytic sphere. Rays that start inside hit its inner surface. */
class Sphere
{
private:
	// The layout is SphereData in shaders/scene.slang (checked in src/shaders.cpp).
	friend struct ShaderLayout;
	Point3f m_center;
	float m_radius;
	MaterialId m_material;
	std::uint32_t m_pad[3] = {0, 0, 0};

public:
	/* Throws std::invalid_argument unless the radius is positive and finite. */
	Sphere(const Point3f &center, float radius, MaterialId material);

	/* The nearest hit with t > 0. The normal faces the ray. */
	std::optional<Intersection> intersect(const Ray &ray) const;

	/* Shadow-ray query: true if the surface is crossed at some tMin < t < tMax. Stops at the first
	 * such crossing instead of looking for the nearest. */
	bool occluded(const Ray &ray, float tMin, float tMax) const;

	/* The sphere's bounding box, with a margin for the rounding error of intersect(). */
	Aabb bounds() const;

	MaterialId material() const;
};

#pragma once
#include <array>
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
	std::uint32_t m_smooth =
		0; // set by Scene::addMesh: 1 with shading data, 3 with a normal map too
	Vec3f m_e2;
	float m_pad2 = 0.f;
	Normal3f m_normal;
	float m_pad3 = 0.f;

	friend class Scene;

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

/* How a triangle is shaded (Scene::addMesh): a unit normal and texture coordinates at each of its
 * vertices a, b, c, interpolated where a ray hits it. The layout is TriangleShadingData in
 * shaders/scene.slang (checked in src/shaders.cpp). */
class alignas(16) TriangleShading
{
private:
	friend struct ShaderLayout;
	Normal3f m_normalA;
	float m_uA = 0.f;
	Normal3f m_normalB;
	float m_vA = 0.f;
	Normal3f m_normalC;
	float m_pad = 0.f;
	TexCoord m_uvB;
	TexCoord m_uvC;

	TriangleShading() = default;

public:
	/* Normals at a, b and c, made unit length (on either side of the triangle: a hit turns them to
	 * face the ray), and texture coordinates there. Throws std::invalid_argument for a normal that
	 * is zero or not finite, or a texture coordinate that is not finite. */
	TriangleShading(const std::array<Normal3f, 3> &normals, const std::array<TexCoord, 3> &uvs);

	/* The triangle's own normal at all three vertices, and the texture coordinates (0, 0), (1, 0)
	 * and (0, 1): the triangle shades as if it had no shading data. */
	static TriangleShading flat(const Triangle &triangle);

	Normal3f normal(int vertex) const;
	TexCoord uv(int vertex) const;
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
	/* The interpolated vertex normal, facing the ray like `normal` (the geometric one), and the
	 * texture coordinates (Scene::intersect; elsewhere `normal` and (0, 0)). */
	Normal3f shadingNormal;
	TexCoord uv{0.f, 0.f};

	Intersection(float t, MaterialId material, const Normal3f &normal)
		: t(t), material(material), normal(normal), shadingNormal(normal)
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

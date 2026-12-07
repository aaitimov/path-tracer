#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include "objects.h"
#include "random.h"

namespace
{
// Rays whose direction makes |cos| below this with the triangle normal are treated as parallel to
// its plane. Using the cosine (rather than the raw determinant, which scales with the triangle's
// size) keeps the test scale invariant. Ray directions are always normalised.
constexpr float kParallelEpsilon = 1e-6f;

// Barycentric coordinates may fall this far outside [0, 1] and still count as a hit. Float error
// can put a ray that passes exactly through an edge or vertex just outside of both triangles
// sharing it; with zero tolerance such rays slip through the crack (about 1 in 100 rays aimed at an
// edge), and a path that ends up inside a closed box never leaves it. The coordinates are relative
// to the triangle, so this is scale invariant. Neighbours overlap by this tiny amount instead of
// leaving a gap.
constexpr float kEdgeEpsilon = 1e-5f;
} // namespace

Triangle::Triangle(const Point3f &a, const Point3f &b, const Point3f &c, MaterialId material)
	: m_a(a), m_b(b), m_c(c), m_material(material)
{
	m_e1 = b - a;
	m_e2 = c - a;
	m_normal = normalize(cross(m_e1, m_e2));
}

/*
	Implementation of Möller-Trumbore intersection algorithm. For details, refer to the article
	by Tomas Möller and Ben Trumbore, "Fast, Minimum Storage Ray/Triangle Intersection",
	1997.
*/
std::optional<Intersection> Triangle::intersect(const Ray &ray) const
{
	// Cheapest rejection first: rays (nearly) parallel to the plane never hit.
	const float cosine = dot(ray.direction, m_normal);
	if (std::abs(cosine) < kParallelEpsilon)
	{
		return std::nullopt;
	}

	// The ray meets the triangle's plane at t = dot(a - origin, normal) / cosine. Reject planes
	// behind the ray by comparing signs, without the division or any of the cross products below.
	const float planeOffset = dot(m_a - ray.origin, m_normal);
	if ((planeOffset > 0.f) != (cosine > 0.f) || planeOffset == 0.f)
	{
		return std::nullopt;
	}

	Vec3f p = cross(ray.direction, m_e2);
	float det = dot(m_e1, p);

	Vec3f t = ray.origin - m_a;
	float u = dot(t, p) / det;

	// One comparison per test (|u - 0.5| <= 0.5 + eps is u in [-eps, 1 + eps]); written as <= so
	// NaN is rejected.
	if (!(std::abs(u - 0.5f) <= 0.5f + kEdgeEpsilon))
	{
		return std::nullopt;
	}

	Vec3f q = cross(t, m_e1);
	float v = dot(ray.direction, q) / det;

	// v and the third barycentric coordinate 1 - u - v must both be >= -eps.
	if (!(std::min(v, 1.f - u - v) >= -kEdgeEpsilon))
	{
		return std::nullopt;
	}
	float tRay = dot(m_e2, q) / det;
	if (tRay > 0)
	{
		// Orient the normal towards the incoming ray so that shading and bounce directions are
		// always on the side the ray arrived from, whatever the triangle's winding.
		const bool front = dot(m_normal, ray.direction) < 0.f;
		const Normal3f normal = front ? m_normal : -m_normal;
		Intersection intersection(tRay, m_material, normal);
		intersection.frontFace = front;
		return std::optional<Intersection>(intersection);
	}
	else
	{
		return std::nullopt;
	}
}

const Normal3f &Triangle::normal() const
{
	return m_normal;
}

MaterialId Triangle::material() const
{
	return m_material;
}

float Triangle::area() const
{
	return glm::length(cross(m_e1, m_e2)) * 0.5f;
}

Aabb Triangle::bounds() const
{
	Aabb box;
	box.grow(m_a);
	box.grow(m_b);
	box.grow(m_c);
	// Pad for the edge tolerance of intersect() (relative to the triangle) and for the rounding
	// error of positions far from the origin.
	const float longestEdge = std::max(glm::length(m_e1), glm::length(m_e2));
	const Vec3f corner = glm::max(glm::abs(box.min), glm::abs(box.max));
	const float farthest = std::max(corner.x, std::max(corner.y, corner.z));
	const float padding = 1e-4f * (longestEdge + farthest);
	box.min -= Vec3f(padding);
	box.max += Vec3f(padding);
	return box;
}

Point3f Triangle::samplePoint(Normal3f &normal) const
{
	normal = m_normal;

	float r1 = rng::nextFloat(), r2 = rng::nextFloat();
	if (r1 + r2 >= 1)
	{
		r1 = 1 - r1;
		r2 = 1 - r2;
	}

	return m_a + m_e1 * r1 + m_e2 * r2;
}

TriangleMesh::Builder &TriangleMesh::Builder::addTriangle(const Point3f &v1, const Point3f &v2,
														  const Point3f &v3, MaterialId material)
{
	m_mesh->m_triangles.emplace_back(v1, v2, v3, material);
	m_mesh->m_area += m_mesh->m_triangles.back().area();
	m_mesh->m_cumulativeArea.push_back(m_mesh->m_area);
	return *this;
}

std::unique_ptr<TriangleMesh> TriangleMesh::Builder::build()
{
	std::vector<Aabb> bounds;
	bounds.reserve(m_mesh->m_triangles.size());
	for (const Triangle &triangle : m_mesh->m_triangles)
	{
		bounds.push_back(triangle.bounds());
	}
	m_mesh->m_bvh = Bvh(bounds);
	return std::move(m_mesh);
}

std::optional<Intersection> TriangleMesh::intersect(const Ray &r) const
{
	std::optional<Intersection> firstHit;
	std::uint32_t firstIndex = 0;
	m_bvh.traverse(r, std::numeric_limits<float>::infinity(),
				   [&](std::uint32_t index, float &tMax) {
					   auto intersection = m_triangles[index].intersect(r);
					   // The BVH visits triangles in no particular order. Of equally distant hits
					   // the lowest index wins, which is what a plain loop over the triangles
					   // gives.
					   if (intersection.has_value() &&
						   (!firstHit.has_value() || intersection->t < firstHit->t ||
							(intersection->t == firstHit->t && index < firstIndex)))
					   {
						   firstHit.emplace(intersection.value());
						   firstIndex = index;
						   tMax = intersection->t;
					   }
					   return false;
				   });
	return firstHit;
}

bool TriangleMesh::occluded(const Ray &r, float tMin, float tMax) const
{
	bool blocked = false;
	m_bvh.traverse(r, tMax, [&](std::uint32_t index, float &) {
		auto intersection = m_triangles[index].intersect(r);
		blocked = intersection.has_value() && intersection->t > tMin && intersection->t < tMax;
		return blocked;
	});
	return blocked;
}

Point3f TriangleMesh::samplePoint(Normal3f &normal) const
{
	// A triangle with probability proportional to its area (pick a point of [0, total area) and
	// find the triangle whose slice of the running total contains it), so that every point of the
	// surface is equally likely and the pdf is 1 / area. A zero-area triangle has an empty slice
	// and is never picked.
	const float target = rng::nextFloat() * m_area;
	const auto slice = std::upper_bound(m_cumulativeArea.begin(), m_cumulativeArea.end(), target);
	const std::size_t index = std::min(static_cast<std::size_t>(slice - m_cumulativeArea.begin()),
									   m_triangles.size() - 1);
	return m_triangles[index].samplePoint(normal);
}

float TriangleMesh::area() const
{
	return m_area;
}

Sphere::Sphere(const Point3f &center, float radius, MaterialId material)
	: m_center(center), m_radius(radius), m_material(material)
{
	if (!(radius > 0.f) || !std::isfinite(radius))
	{
		throw std::invalid_argument("A sphere needs a positive, finite radius");
	}
}

namespace
{
/* Solves |origin + t * direction - center| = radius for a unit direction. False if the ray's line
 * misses. */
bool sphereRoots(const Ray &ray, const Point3f &center, float radius, float &t0, float &t1)
{
	const Vec3f oc = ray.origin - center;
	const float b = dot(oc, ray.direction);
	const float c = dot(oc, oc) - radius * radius;
	const float discriminant = b * b - c;
	if (!(discriminant >= 0.f))
	{
		return false;
	}
	const float root = std::sqrt(discriminant);
	t0 = -b - root;
	t1 = -b + root;
	return true;
}
} // namespace

std::optional<Intersection> Sphere::intersect(const Ray &ray) const
{
	float t0, t1;
	if (!sphereRoots(ray, m_center, m_radius, t0, t1))
	{
		return std::nullopt;
	}
	const float t = t0 > 0.f ? t0 : t1;
	if (!(t > 0.f))
	{
		return std::nullopt;
	}

	Normal3f normal = (ray.origin + ray.direction * t - m_center) / m_radius;
	// Face the incoming ray, as the triangles do (matters for rays that start inside).
	if (dot(normal, ray.direction) > 0.f)
	{
		normal = -normal;
	}
	return Intersection(t, m_material, normal);
}

bool Sphere::occluded(const Ray &ray, float tMin, float tMax) const
{
	float t0, t1;
	if (!sphereRoots(ray, m_center, m_radius, t0, t1))
	{
		return false;
	}
	return (t0 > tMin && t0 < tMax) || (t1 > tMin && t1 < tMax);
}

MaterialId Sphere::material() const
{
	return m_material;
}

bool TriangleMesh::allMaterialIdsValid(std::size_t materialCount) const
{
	return std::all_of(m_triangles.begin(), m_triangles.end(),
					   [materialCount](const Triangle &t) { return t.material() < materialCount; });
}

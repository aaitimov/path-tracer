#pragma once
#include <optional>
#include <vector>
#include "bvh.h"
#include "geometry.h"
#include "material.h"
#include "objects.h"

/* The ray queries of shaders/scene.slang, on a scene's arrays (defined in src/shaders.cpp). */
struct SceneArrays
{
	const std::vector<Triangle> &triangles;
	const std::vector<Sphere> &spheres;
	const std::vector<Material> &materials;
	const Bvh &bvh;
};

/* The nearest hit at a distance above 0. */
std::optional<Intersection> intersectScene(const SceneArrays &scene, const Ray &ray);

/* The slab test of the BVH traversal: does the ray enter the box at a distance in [0, tMax]?
 * (Exposed for testing.) */
bool rayEntersBox(const Aabb &box, const Ray &ray, float tMax);

/* True if some surface is crossed at a distance in (tMin, tMax). */
bool occludedInScene(const SceneArrays &scene, const Ray &ray, float tMin, float tMax);

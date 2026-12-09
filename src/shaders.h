#pragma once
#include <optional>
#include <vector>
#include "bvh.h"
#include "camera.h"
#include "color.h"
#include "light.h"
#include "random.h"
#include "geometry.h"
#include "material.h"
#include "objects.h"

/* The queries of shaders/scene.slang and shaders/lights.slang, on a scene's arrays (defined in
 * src/shaders.cpp). */
struct SceneArrays
{
	const std::vector<Triangle> &triangles;
	const std::vector<Sphere> &spheres;
	const std::vector<Material> &materials;
	const Bvh &bvh;
	const AreaLights &areaLights;
	const std::vector<PointLight> &pointLights;
};

/* The nearest hit at a distance above 0. */
std::optional<Intersection> intersectScene(const SceneArrays &scene, const Ray &ray);

/* The slab test of the BVH traversal: does the ray enter the box at a distance in [0, tMax]?
 * (Exposed for testing.) */
bool rayEntersBox(const Aabb &box, const Ray &ray, float tMax);

/* True if some surface is crossed at a distance in (tMin, tMax). */
bool occludedInScene(const SceneArrays &scene, const Ray &ray, float tMin, float tMax);

/* Picks a light and a direction towards it from `from`; the scene must have a light. */
LightSample sampleLightInScene(const SceneArrays &scene, const Point3f &from, Rng &rng);

/* The pdf sampleLightInScene gives the direction from `from` to `point` on an emitting surface
 * whose normal there, on the side facing `from`, is `normal`. */
float lightPdfInScene(const SceneArrays &scene, const Point3f &from, const Point3f &point,
					  const Normal3f &normal);

/* True if nothing lies between the two points (apart from surfaces right at either end). */
bool pointVisibleInScene(const SceneArrays &scene, const Point3f &from, const Point3f &point);

/* The light arriving at ray.origin from ray.direction, estimated with one random path. */
Color tracePathInScene(const SceneArrays &scene, const Ray &ray, Rng &rng);

/* Adds `samples` samples to pixel (x, y), whose mean over `before` earlier samples is `mean`, and
 * returns the new mean. `rng` is the pixel's stream for this pass. */
Color renderPixelInScene(const SceneArrays &scene, const Camera &camera, unsigned x, unsigned y,
						 unsigned before, unsigned samples, const Color &mean, const Rng &rng);

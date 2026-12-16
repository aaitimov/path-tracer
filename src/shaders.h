#pragma once
#include <cstdint>
#include <optional>
#include <vector>
#include "bvh.h"
#include "camera.h"
#include "environment.h"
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
	const std::vector<TriangleShading> &shading; // one per triangle
	const std::vector<Material> &materials;
	const std::vector<TextureData> &textures;
	const std::vector<std::uint32_t> &texels; // of all textures (TextureData::offset)
	const Bvh &bvh;
	const AreaLights &areaLights;
	const AreaLights &translucent; // the translucent triangles, which light sampling aims at too
	const std::vector<PointLight> &pointLights;
	const Sky &sky;
	const Environment &environment; // replaces the sky if not empty
	const EnvironmentDistribution &environmentDistribution;
};

/* The colour of texture `texture` at texture coordinates `uv`, as linear colour, averaged over
 * `footprint` in texture coordinates (bilinear in the finest level for 0, trilinear in its mipmaps
 * otherwise; see textureColor in shaders/scene.slang). */
Color textureColorInScene(const SceneArrays &scene, TextureId texture, const TexCoord &uv,
						  float footprint = 0.f);

/* Material `material` at texture coordinates `uv`, with its textures applied there (materialAt in
 * shaders/scene.slang). */
Material materialAtInScene(const SceneArrays &scene, MaterialId material, const TexCoord &uv);

/* The nearest hit at a distance above 0, for a ray whose cone is `coneWidth` wide at its origin and
 * widens by `coneSpread` per unit of distance (Intersection::footprint; intersectScene in
 * shaders/scene.slang). */
std::optional<Intersection> intersectScene(const SceneArrays &scene, const Ray &ray,
										   float coneWidth = 0.f, float coneSpread = 0.f);

/* The slab test of the BVH traversal: does the ray enter the box at a distance in [0, tMax]?
 * (Exposed for testing.) */
bool rayEntersBox(const Aabb &box, const Ray &ray, float tMax);

/* Picks a light and a direction towards it from `from`; the scene must have a light. */
LightSample sampleLightInScene(const SceneArrays &scene, const Point3f &from, Rng &rng);

/* The pdf sampleLightInScene gives the direction from `from` to `point` on an emitting surface
 * whose normal there, on the side facing `from`, is `normal`. */
float lightPdfInScene(const SceneArrays &scene, const Point3f &from, const Point3f &point,
					  const Normal3f &normal);

/* The density per unit solid angle with which light sampling picks `direction` (unit length) on
 * the environment map, without the choice between lights; 0 if it is not sampled. */
float environmentPdfInScene(const SceneArrays &scene, const Vec3f &direction);

/* True if nothing lies between the two points (apart from surfaces right at either end). */
bool pointVisibleInScene(const SceneArrays &scene, const Point3f &from, const Point3f &point);

/* The light arriving at ray.origin from ray.direction, estimated with one random path. One Rng is
 * one path (see Renderer::tracePath). */
Color tracePathInScene(const SceneArrays &scene, const Ray &ray, Rng &rng);

/* What the GPU kernel (shaders/gpu.slang) reads for one pass, with the layout of its Pass struct:
 * the camera, the random seed, the sample counts and the sizes of the scene's arrays. */
struct GpuPass
{
	std::uint32_t camera[16]; // the Camera's leading members, laid out as CameraData
	std::uint32_t seedLow;
	std::uint32_t seedHigh;
	std::uint32_t before;
	std::uint32_t samples;
	std::uint32_t nodeCount;
	std::uint32_t areaTriangleCount;
	std::uint32_t pointLightCount;
	float lightArea;
	std::uint32_t translucentTriangleCount;
	float translucentArea;
	std::uint32_t firstRow; // of the band of rows a GPU job renders
	std::uint32_t rows;		// in the band
	std::uint32_t threads;	// started for the band; thread i renders pixels i, i + threads, ...
	float skyHorizon[3];
	float skyZenith[3];
	std::uint32_t environmentWidth; // 0: no environment map
	std::uint32_t environmentHeight;
	float environmentIntensity;
	float environmentRotation;		  // radians
	std::uint32_t environmentSampled; // 1 if light sampling picks the environment map
};

/* A GpuPass with the sizes of the scene's arrays filled in and the rest zero. */
GpuPass gpuPassOf(const SceneArrays &scene);

/* Sets the pass's camera, seed and sample counts: for adding `samples` samples to every pixel,
 * which have `before` so far, in a render with `seed`. On the GPU, the pass is then what
 * renderPixelInScene is on the CPU. */
void setGpuPass(GpuPass &gpuPass, const Camera &camera, std::uint64_t seed, unsigned before,
				unsigned samples);

/* Adds `samples` samples to pixel (x, y), whose mean over `before` earlier samples is `mean`, and
 * returns the new mean, in a render with `seed`. Sample n of a pixel draws its random numbers from
 * Rng(seed, x, y, n), counted from 0. */
Color renderPixelInScene(const SceneArrays &scene, const Camera &camera, unsigned x, unsigned y,
						 unsigned before, unsigned samples, const Color &mean, std::uint64_t seed);

/* What a denoiser needs of pixel (x, y) besides its colour: the albedo of the surface it sees, and
 * that surface's normal (as a colour, -1 to 1), each the mean over the pixel's first `samples`
 * samples (pixelFeatures in shaders/path.slang). */
void pixelFeaturesInScene(const SceneArrays &scene, const Camera &camera, unsigned x, unsigned y,
						  unsigned samples, std::uint64_t seed, Color &albedo, Color &normal);

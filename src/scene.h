#pragma once
#include <atomic>
#include <cassert>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>
#include "bvh.h"
#include "environment.h"
#include "geometry.h"
#include "random.h" // Rng
#include "objects.h"
#include "light.h"
#include "shaders.h"

class Scene
{
private:
	// Flat arrays: the triangles of all meshes together, which the BVH covers. updateBvh reorders
	// them (and the area lights' indices into them) into the tree's leaf order, so that the
	// traversal reads a leaf's triangles directly, without an index array; hence mutable, guarded
	// like the tree.
	mutable std::vector<Triangle> m_triangles;
	mutable std::vector<TriangleShading> m_shading; // one per triangle
	std::vector<Material> m_materials;
	std::vector<TextureData> m_textures;
	std::vector<std::uint32_t> m_texels; // of all textures, one after the other
	std::vector<PointLight> m_pointLights;
	mutable AreaLights m_areaLights;  // the triangles whose material emits
	mutable AreaLights m_translucent; // the translucent triangles worth aiming at (updateBvh)
	bool m_translucentSampling = true;
	Sky m_sky;										   // black: no sky
	Environment m_environment;						   // replaces the sky if not empty
	EnvironmentDistribution m_environmentDistribution; // of m_environment, for light sampling

	// Built by the first query after something was added. Queries run on many threads at once, so
	// the build is guarded; adding while querying is not allowed.
	mutable Bvh m_bvh;
	mutable std::atomic<bool> m_bvhStale{false};
	mutable std::mutex m_bvhMutex;

	void updateBvh() const;

public:
	/* Adds a texture and its mipmaps (mipmapLevels, averaged as `encoding`: sRGB for colour) to the
	 * scene's table and returns its id, for Material::textured. Throws std::length_error if the
	 * scene's texels would no longer fit 32-bit indices. */
	TextureId addTexture(const Texture &texture, TextureEncoding encoding = TextureEncoding::srgb);

	/* Adds a material to the scene's table and returns its id. Objects and lights refer to
	 * materials by id. Throws std::invalid_argument for a texture not added yet. */
	MaterialId addMaterial(const Material &material);

	/* The material with this id. The id comes from addMaterial of this scene (or an Intersection
	 * from it). */
	const Material &material(MaterialId id) const
	{
		assert(id < m_materials.size());
		return m_materials[id];
	}

	/* The add functions below throw std::invalid_argument if an object uses a material id that has
	 * not been added yet, so queries can index the table without checking. */

	/* Triangles whose material emits are lights as well as surfaces. `shading` has the vertex
	 * normals and texture coordinates of each triangle (smooth shading); empty for flat triangles
	 * (TriangleShading::flat). Also throws if it is neither empty nor one per triangle. */
	void addMesh(const std::vector<Triangle> &mesh,
				 const std::vector<TriangleShading> &shading = {});

	void addPointLight(const PointLight &light);

	/* The light arriving along rays that hit nothing. It lights the scene too, but is not a light
	 * for numberOfLights and sampleLight: only rays that leave the scene find it. */
	void setSky(const Sky &sky);

	/* Whether light sampling also aims at translucent surfaces with a light inside (lampshades;
	 * Material::isTranslucent), on by default. Off, the image is the same, only noisier where
	 * light comes through them: for comparing the two. */
	void setTranslucentSampling(bool on);

	/* An environment map, which replaces the sky (setSky) for rays that hit nothing; an empty one
	 * leaves the sky. Unlike the sky it is a light for numberOfLights and sampleLight, unless it is
	 * all black. Throws
	 * std::invalid_argument if its texels are not width x height x 3, if one size is 0 and the
	 * other not, if it has more than 2^32 - 1 texel values, or for an intensity or rotation that
	 * setEnvironmentIntensity or setEnvironmentRotation would reject. */
	void setEnvironment(Environment environment);

	/* The environment map's intensity, in [0, 1e6], and rotation, in degrees in [-1e6, 1e6]
	 * (without copying its texels). Throw std::invalid_argument outside those. */
	void setEnvironmentIntensity(float intensity);
	void setEnvironmentRotation(float degrees);

	const Environment &environment() const;

	std::optional<Intersection> intersect(const Ray &r) const;

	/* The number of lights that sampleLight chooses between: each point light or sun, plus one for
	 * all the emitting triangles together, plus one for the environment map. */
	unsigned numberOfLights() const;

	/* Picks a light at random (with numbers from `rng`) and a direction towards it from `from`, and
	 * checks that nothing is in the way. Throws std::logic_error if the scene has no light. */
	LightSample sampleLight(const Point3f &from, Rng &rng) const;

	/* The pdf sampleLight would give the direction from `from` to the point `point` of an emitting
	 * surface; `normal` is the surface normal there, on the side facing `from`. */
	float lightPdfSolidAngle(const Point3f &from, const Point3f &point,
							 const Normal3f &normal) const;

	/* True if no opaque surface lies between the two points. Occluders at `pointFrom` count: a
	 * point on a surface must first be moved off it (as the renderer does, offsetFrom in
	 * shaders/scene.slang). Near `point` they do not, so a point on a light is not shadowed by
	 * the light. */
	bool isPointVisible(const Point3f &pointFrom, const Point3f &point) const;

	/* The arrays the shaders read, with the BVH up to date. */
	SceneArrays arrays() const;
};

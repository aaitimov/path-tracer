#pragma once
#include <cassert>
#include <vector>
#include <memory>
#include <optional>
#include "geometry.h"
#include "random.h"
#include "objects.h"
#include "light.h"

class Scene
{
private:
	std::vector<TriangleMesh> m_objects;
	std::vector<Material> m_materials;
	std::vector<Sphere> m_spheres;
	std::vector<PointLight> m_pointLights;
	AreaLights m_areaLights; // the triangles of m_objects whose material emits

public:
	/* Adds a material to the scene's table and returns its id. Objects and lights refer to
	 * materials by id. */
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

	/* Triangles whose material emits are lights as well as surfaces. */
	void addObject(std::unique_ptr<TriangleMesh> objectPtr);

	/* Also throws for an emitting material: spheres cannot be sampled as lights yet. */
	void addSphere(const Sphere &sphere);

	void addPointLight(const PointLight &light);

	std::optional<Intersection> intersect(const Ray &r) const;

	/* The number of lights that sampleLight chooses between: each point light, plus one for all the
	 * emitting triangles together. */
	unsigned numberOfLights() const;

	/* Picks a light at random and a direction towards it from `from`, and checks that nothing is in
	 * the way. Throws std::logic_error if the scene has no light. */
	LightSample sampleLight(const Point3f &from) const;

	/* The pdf sampleLight would give the direction from `from` to the point `point` of an emitting
	 * surface; `normal` is the surface normal there, on the side facing `from`. */
	float lightPdfSolidAngle(const Point3f &from, const Point3f &point,
							 const Normal3f &normal) const;

	bool isPointVisible(const Point3f &pointFrom, const Point3f &point) const;
};

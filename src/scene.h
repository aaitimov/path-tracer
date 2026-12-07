#pragma once
#include <cassert>
#include <vector>
#include <memory>
#include <optional>
#include "geometry.h"
#include "random.h"
#include "objects.h"
#include "light.h"

class Light;

class Scene
{
private:
	std::vector<std::unique_ptr<TriangleMesh>> m_objects;
	std::vector<Material> m_materials;
	std::vector<Sphere> m_spheres;
	std::vector<std::unique_ptr<Light>> m_lights;

public:
	Scene() {};

	/* Adds a material to the scene's table and returns its id. Objects and lights refer to materials by id. */
	MaterialId addMaterial(const Material &material);

	/* The material with this id. The id comes from addMaterial of this scene (or an Intersection from it). */
	const Material &material(MaterialId id) const
	{
		assert(id < m_materials.size());
		return m_materials[id];
	}

	/* The add functions below throw std::invalid_argument if an object or light uses a material id that has
	 * not been added yet, so queries can index the table without checking. */
	void addObject(std::unique_ptr<TriangleMesh> objectPtr);

	void addSphere(const Sphere &sphere);

	/* Returns light source ID */
	int addLightSource(std::unique_ptr<Light> lightSourcePtr);

	std::optional<Intersection> getIntersection(const Ray &r) const;

	const Light &chooseRandomLight() const;

	unsigned numberOfLights() const;

	bool isPointVisible(const Vec3f &pointFrom, const Vec3f &point) const;
};

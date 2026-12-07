#pragma once
#include <vector>
#include <memory>
#include <optional>
#include "geometry.h"
#include "random.h"
#include "objects.h"
#include "light.h"
#include "sphere.h"

class Light;

class Scene
{
private:
	std::vector<std::unique_ptr<TriangleMesh>> m_objects;
	std::vector<Sphere> m_spheres;
	std::vector<std::unique_ptr<Light>> m_lights;

public:
	Scene() {};

	void addObject(std::unique_ptr<TriangleMesh> objectPtr);

	void addSphere(const Sphere &sphere);

	/* Returns light source ID */
	int addLightSource(std::unique_ptr<Light> lightSourcePtr);

	std::optional<Intersection> getIntersection(const Ray &r) const;

	const Light &chooseRandomLight() const;

	unsigned numberOfLights() const;

	bool isPointVisible(const Vec3f &pointFrom, const Vec3f &point) const;
};

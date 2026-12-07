#pragma once
#include <cstddef>
#include <memory>
#include "geometry.h"
#include "objects.h"
#include "scene.h"

class Scene;

class Light
{
public:
	virtual ~Light() = default;

	virtual Color sampleEmission(const Scene &scene, const Point3f &surfacePoint,
								 const Normal3f &normal, float &pdf, Ray &lightRay) const = 0;

	virtual std::optional<Intersection> intersect(const Ray &ray) const = 0;

	/* True if every material id the light refers to is valid for a material table with
	 * `materialCount` entries, i.e. smaller than `materialCount`. */
	virtual bool allMaterialIdsValid(std::size_t materialCount) const = 0;
};

class AreaLight : public Light
{
private:
	std::unique_ptr<TriangleMesh> m_shape;
	Color m_emissiveColor;

public:
	AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor);

	Color sampleEmission(const Scene &scene, const Point3f &surfacePoint,
						 const Normal3f &surfaceNormal, float &pdf, Ray &lightRay) const override;

	std::optional<Intersection> intersect(const Ray &ray) const override;

	bool allMaterialIdsValid(std::size_t materialCount) const override;
};

class PointLight : public Light
{
private:
	Point3f m_point;
	Color m_emissiveColor;
	float m_intensity;

public:
	PointLight(const Point3f &point, const Color &emissiveColor, float intensity);

	Color sampleEmission(const Scene &scene, const Point3f &surfacePoint,
						 const Normal3f &surfaceNormal, float &pdf, Ray &lightRay) const override;

	std::optional<Intersection> intersect(const Ray &ray) const override;

	bool allMaterialIdsValid(std::size_t materialCount) const override;
};

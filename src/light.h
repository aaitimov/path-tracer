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

	/* True for a light that is a single point: no ray can hit it, so it can only be reached by
	 * sampling it. */
	virtual bool isDelta() const = 0;

	/* The probability density, per unit solid angle at `from`, with which sampleEmission picks the
	 * point `point` on this light. `normal` is the light's unit surface normal at `point` on the
	 * side that faces `from` (for an emitting side that is the winding normal, which is also what
	 * Intersection::normal is for a front-face hit). Same pdf as sampleEmission reports for it;
	 * 0 for a light that cannot be hit, and for a point whose normal faces away from `from`. */
	virtual float pdfSolidAngle(const Point3f &from, const Point3f &point,
								const Normal3f &normal) const = 0;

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

	/* Emits towards the side its triangles' winding normals face, like sampleEmission: a ray that
	 * hits the other side gets the surface but no emission. */
	std::optional<Intersection> intersect(const Ray &ray) const override;

	bool isDelta() const override;

	float pdfSolidAngle(const Point3f &from, const Point3f &point,
						const Normal3f &normal) const override;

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

	bool isDelta() const override;

	float pdfSolidAngle(const Point3f &from, const Point3f &point,
						const Normal3f &normal) const override;

	bool allMaterialIdsValid(std::size_t materialCount) const override;
};

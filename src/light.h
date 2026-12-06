#pragma once
#include <memory>
#include "geometry.h"
#include "objects.h"
#include "scene.h"

class Scene;

struct LightSample
{
	Ray ray;
	Triangle surface;
	Vec3f point;

	LightSample(const Vec3f &point, const Ray &ray, const Triangle &surface);
};
class Light
{
public:
	virtual ~Light() = default;

	virtual Color sampleEmission(const Scene &scene, const Vec3f &surfacePoint, const Vec3f &normal, float &pdf, Ray &lightRay) const = 0;

	virtual std::optional<Intersection> getIntersection(const Ray &ray) const = 0;
};

class AreaLight : public Light
{
private:
	std::unique_ptr<TriangleMesh> m_shape;
	Color m_emissiveColor;

public:
	AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor);

	Color sampleEmission(const Scene &scene, const Vec3f &surfacePoint, const Vec3f &surfaceNormal, float &pdf, Ray &lightRay) const override;

	std::optional<Intersection> getIntersection(const Ray &ray) const override;
};

class PointLight : public Light
{
private:
	Vec3f m_point;
	Color m_emissiveColor;
	float m_intensity;

public:
	PointLight(const Vec3f &point, const Color &emissiveColor, float intensity);

	Color sampleEmission(const Scene &scene, const Vec3f &surfacePoint, const Vec3f &surfaceNormal, float &pdf, Ray &lightRay) const override;

	std::optional<Intersection> getIntersection(const Ray &ray) const override;
};

#pragma once
#include <memory>
#include "geometry.h"
#include "objects.h"

class AbstractLight;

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
	virtual Vec3f samplePoint(float &pdf) const = 0;

	virtual Color emission(const Vec3f point) const = 0;

	virtual std::optional<Intersection> getIntersection(const Ray &ray) const = 0;
};

class AreaLight : public Light
{
private:
	std::unique_ptr<TriangleMesh> m_shape;
	Color m_emissiveColor;

public:
	AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor);

	Vec3f samplePoint(float &pdf) const;

	Color emission(const Vec3f point) const;

	std::optional<Intersection> getIntersection(const Ray &ray) const;
};

class PointLight : public Light
{
private:
	Vec3f m_point;
	Color m_emissiveColor;
	float m_intensity;

public:
	PointLight(const Vec3f &point, const Color &emissiveColor, float intensity);

	Vec3f samplePoint(float &pdf) const;

	Color emission(const Vec3f point) const;

	std::optional<Intersection> getIntersection(const Ray &ray) const = 0;
};
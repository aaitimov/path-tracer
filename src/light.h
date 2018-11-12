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

class LightSource
{
  private:
	std::unique_ptr<TriangleMesh> m_shape;

  public:
	LightSource(std::unique_ptr<TriangleMesh> shape);

	LightSample sampleLight(const Vec3f &point) const;

	float pdf(Ray &ray) const;

	Ray generateRay(float u1, float u2) const;

	const TriangleMesh &getShape() const;
};
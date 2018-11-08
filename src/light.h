#pragma once
#include <memory>
#include "objects.h"

class AbstractLight;

struct LightSample
{
	Ray ray;
	Triangle surface;

	LightSample(const Ray &ray, const Triangle &surface);
};

class LightSource
{
private:
	std::unique_ptr<TriangleMesh> m_shape;

public:
	LightSource(std::unique_ptr<TriangleMesh> shape);

	std::unique_ptr<LightSample> sampleLight(Vec3 point) const;

	double pdf(Ray &ray) const;

	Ray generateRay(double u1, double u2) const;

	const TriangleMesh &getShape() const;
};
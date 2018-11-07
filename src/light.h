#pragma once
#include <memory>
#include "objects.h"

class AbstractLight;

struct LightSample
{
	Ray ray;
	std::shared_ptr<LightSource> source;
	std::shared_ptr<Triangle> surface;

	LightSample(Ray ray, std::shared_ptr<LightSource> source, std::shared_ptr<Triangle> surface);
};

class LightSource
{
private:
	std::shared_ptr<TriangleMesh> m_shape;

public:
	LightSource(std::shared_ptr<TriangleMesh> shape);

	std::unique_ptr<LightSample> sampleLight(Vec3 point) const;

	double pdf(Ray &ray) const;

	Ray generateRay(double u1, double u2) const;
	
	std::shared_ptr<TriangleMesh> getShape() const;
};
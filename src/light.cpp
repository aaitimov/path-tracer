#include <iostream>
#include "light.h"
#include "sample.h"

LightSample::LightSample(Ray ray, std::shared_ptr<LightSource> source, std::shared_ptr<Triangle> surface)
	: ray(ray), source(source), surface(surface) {}

LightSource::LightSource(std::shared_ptr<TriangleMesh> shape) : m_shape(shape) {}

std::shared_ptr<TriangleMesh> LightSource::getShape() const
{
	return m_shape;
}

std::unique_ptr<LightSample> LightSource::sampleLight(Vec3 point) const
{
	Random r;

	int index = r.nextInt(0, m_shape->triangles().size() - 1);
	std::shared_ptr<Triangle> randomTriangle = m_shape->triangles()[r.nextInt[0, m_shape->triangles().size() - 1]];
	Vec3 randomPoint = randomTriangle->samplePoint();
	Ray ray(point, normalize(randomPoint - point));
	return std::make_unique<LightSample>(ray, this, randomTriangle);
}

double LightSource::pdf(Ray &ray) const
{
	Intersection i = m_shape->getIntersection(ray);
	return dot(ray.direction, ray.direction) / (std::abs(dot(i.surface->getNormal(), ray.direction * -1)) * m_shape->area());
}

Ray LightSource::generateRay(double u1, double u2) const
{
	Random r;
	std::shared_ptr<Triangle> randomTriangle = m_shape->triangles()[r.nextInt[0, m_shape->triangles().size() - 1]];
	Vec3 randomPoint = randomTriangle->samplePoint();

	Vec3 hemisphereSample = uniformHemisphereSample(u1, u2);
	Vec3 direction = sampleToWorldCoordinates(hemisphereSample, randomTriangle->getNormal());

	return Ray(randomPoint, normalize(direction));
}
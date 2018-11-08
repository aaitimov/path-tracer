#include <iostream>
#include "light.h"
#include "sample.h"
#include "random.h"

LightSample::LightSample(const Ray &ray, const Triangle &surface)
	: ray(ray), surface(surface) {}

LightSource::LightSource(std::unique_ptr<TriangleMesh> shape) : m_shape(std::move(m_shape)) {}

const TriangleMesh &LightSource::getShape() const
{
	return *m_shape;
}

std::unique_ptr<LightSample> LightSource::sampleLight(Vec3 point) const
{
	Random r;
	const Triangle &randomTriangle = m_shape->triangles()[r.nextInt(0, m_shape->triangles().size() - 1)];
	Vec3 randomPoint = randomTriangle.samplePoint();
	Ray ray(point, normalize(randomPoint - point));
	return std::make_unique<LightSample>(ray, randomTriangle);
}

double LightSource::pdf(Ray &ray) const
{
	auto intersection = m_shape->getIntersection(ray);
	return dot(ray.direction, ray.direction) /
		   (std::abs(dot(intersection->surface.getNormal(), ray.direction * -1)) * m_shape->area());
}

Ray LightSource::generateRay(double u1, double u2) const
{
	Random r;
	const Triangle &randomTriangle = m_shape->triangles()[r.nextInt(0, m_shape->triangles().size() - 1)];
	Vec3 randomPoint = randomTriangle.samplePoint();

	Vec3 hemisphereSample = uniformHemisphereSample(u1, u2);
	Vec3 direction = sampleToWorldCoordinates(hemisphereSample, randomTriangle.getNormal());

	return Ray(randomPoint, normalize(direction));
}
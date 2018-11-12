#include <iostream>
#include "light.h"
#include "sample.h"
#include "random.h"

LightSample::LightSample(const Vec3f &point, const Ray &ray, const Triangle &surface)
	: point(point), ray(ray), surface(surface) {}

LightSource::LightSource(std::unique_ptr<TriangleMesh> shape) : m_shape(std::move(shape)) {}

LightSample LightSource::sampleLight(const Vec3f &point) const
{
	Random r;
	const Triangle &randomTriangle = m_shape->triangles()[r.nextInt(0, m_shape->triangles().size() - 1)];
	Vec3 randomPoint = randomTriangle.samplePoint();
	Ray ray(point, normalize(randomPoint - point));
	return LightSample(randomPoint, ray, randomTriangle);
}

float LightSource::pdf(Ray &ray) const
{
	return 1.0f / m_shape->area();
}

Ray LightSource::generateRay(float u1, float u2) const
{
	Random r;
	const Triangle &randomTriangle = m_shape->triangles()[r.nextInt(0, m_shape->triangles().size() - 1)];
	Vec3 randomPoint = randomTriangle.samplePoint();

	Vec3 hemisphereSample = uniformHemisphereSample(u1, u2);
	Vec3 direction = sampleToWorldCoordinates(hemisphereSample, randomTriangle.getNormal());

	return Ray(randomPoint, normalize(direction));
}

const TriangleMesh &LightSource::getShape() const
{
	return *m_shape;
}
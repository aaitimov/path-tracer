#include "light.h"
#include <cmath>
#include <stdexcept>

AreaLight::AreaLight(std::unique_ptr<TriangleMesh> shape, const Color &emissiveColor)
	: m_shape(std::move(shape)), m_emissiveColor(emissiveColor)
{
	// The sampling pdf divides by the area, and a surface without area has no points to sample.
	if (m_shape == nullptr || !(m_shape->area() > 0.f))
	{
		throw std::invalid_argument("An area light needs a shape with a positive area");
	}
}

Color AreaLight::sampleEmission(const Scene &scene, const Point3f &surfacePoint,
								const Normal3f &surfaceNormal, float &pdf, Ray &lightRay) const
{
	Normal3f lightNormal;
	Point3f pointSample = m_shape->samplePoint(lightNormal);
	lightRay = Ray(surfacePoint, normalize(pointSample - surfacePoint));

	// The light emits only on the side its normal faces; edge-on samples (cos = 0) are discarded
	// too, since the solid angle pdf below divides by cos.
	float cosTheta = dot(lightNormal, lightRay.direction * -1.f);
	if (cosTheta <= 0.f)
	{
		pdf = 0.f;
		return Color();
	}
	pdf = pdfSolidAngle(surfacePoint, pointSample, lightNormal);

	if (scene.isPointVisible(surfacePoint, pointSample))
	{
		return m_emissiveColor;
	}
	return Color();
}

std::optional<Intersection> AreaLight::intersect(const Ray &ray) const
{
	auto intersection = m_shape->intersect(ray);
	// Only the side the winding normal faces emits (see sampleEmission).
	if (intersection.has_value() && intersection->frontFace)
	{
		intersection->emission = m_emissiveColor;
		intersection->light = this;
	}
	return intersection;
}

bool AreaLight::isDelta() const
{
	return false;
}

float AreaLight::pdfSolidAngle(const Point3f &from, const Point3f &point,
							   const Normal3f &normal) const
{
	// Points are picked uniformly by area (density 1 / area); converting to solid angle at `from`
	// multiplies by distance^2 / cos, with cos the angle between the light's normal and the
	// direction towards `from`.
	const Vec3f toFrom = from - point;
	const float distanceSquared = lengthSquared(toFrom);
	const float cosTheta = dot(normal, toFrom) / std::sqrt(distanceSquared);
	if (!(cosTheta > 0.f))
	{
		return 0.f;
	}
	return distanceSquared / (m_shape->area() * cosTheta);
}

bool AreaLight::allMaterialIdsValid(std::size_t materialCount) const
{
	return m_shape->allMaterialIdsValid(materialCount);
}

PointLight::PointLight(const Point3f &point, const Color &emissiveColor, float intensity)
	: m_point(point), m_emissiveColor(emissiveColor), m_intensity(intensity)
{
}

Color PointLight::sampleEmission(const Scene &scene, const Point3f &surfacePoint,
								 const Normal3f &surfaceNormal, float &pdf, Ray &lightRay) const
{
	pdf = 1.f;
	lightRay = Ray(surfacePoint, m_point - surfacePoint);
	if (!scene.isPointVisible(surfacePoint, m_point))
	{
		return Color();
	}
	float r2 = lengthSquared(m_point - surfacePoint);
	if (r2 < 1e-12f)
	{
		return Color(); // the shaded point is at the light: the 1/r^2 falloff would be infinite
	}
	return m_emissiveColor * m_intensity * kInvPi / (4 * r2);
}

std::optional<Intersection> PointLight::intersect(const Ray &ray) const
{
	return std::nullopt;
}

bool PointLight::isDelta() const
{
	return true;
}

float PointLight::pdfSolidAngle(const Point3f &, const Point3f &, const Normal3f &) const
{
	return 0.f;
}

bool PointLight::allMaterialIdsValid(std::size_t) const
{
	return true;
}

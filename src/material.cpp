#include <cmath>
#include <algorithm>
#include <iostream>
#include "sample.h"
#include "material.h"

BRDFSample::BRDFSample(Ray reflected, Color brdf, double pdf)
	: reflected(reflected), brdf(brdf), pdf(pdf) {}

BRDFSample::BRDFSample(double u1, double u2, Ray reflected, Color brdf, double pdf)
	: u1(u1), u2(u2), reflected(reflected), brdf(brdf), pdf(pdf) {}

Material::Material() : m_color(0, 0, 0), m_brdfType(DIFFUSE), m_emission(0, 0, 0) {}

Material::Material(const Color &color, BRDFType brdfType, const Color &emission)
	: m_color(color), m_brdfType(brdfType), m_emission(emission) {}

Material::Material(const Material &other)
{
	m_color = other.m_color;
	m_brdfType = other.m_brdfType;
	m_emission = other.m_emission;
}

const Color &Material::getColor() const
{
	return m_color;
}

BRDFType Material::getBRDFType() const
{
	return m_brdfType;
}

const Color &Material::getEmission() const
{
	return m_emission;
}

BRDFSample Material::sampleBRDF(double u1, double u2, Ray &ray, Vec3 intersectionPoint, Vec3 normal) const
{
	Random r;
	double p = r.nextDouble();
	if ((m_brdfType == DIFFUSE && p < 0.9) ||
		(m_brdfType == SPECULAR && p < 0.1))
	{
		Vec3 sample = cosineWeightedHemisphereSample(u1, u2);
		Vec3 newDirection = sampleToWorldCoordinates(sample, normal);
		Ray reflected(intersectionPoint, normalize(newDirection));

		return BRDFSample(u1, u2, reflected, m_color / M_PI, dot(reflected.direction, normal) / M_PI);
	}
	else
	{
		Ray reflected(intersectionPoint, normalize(ray.direction - normal * dot(normal, ray.direction) * 2));
		return BRDFSample(reflected, m_color / dot(reflected.direction, normal), 1);
	}
}
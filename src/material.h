#pragma once
#include <memory>
#include "color.h"
#include "geometry.h"
#include "random.h"

enum BRDFType
{
	DIFFUSE,
	SPECULAR
};

struct BRDFSample
{
	Ray reflected;
	Color brdf;
	double pdf;
	double u1;
	double u2;

	BRDFSample(Ray reflected, Color brdf, double pdf);

	BRDFSample(double u1, double u2, Ray reflected, Color brdf, double pdf);
};

class Material
{

  private:
	Color m_color;
	BRDFType m_brdfType;
	Color m_emission;

  public:
	Material();

	Material(const Color &color, BRDFType brdfType, const Color &emission);

	Material(const Material &);

	const Color &getColor() const;

	BRDFType getBRDFType() const;

	const Color &getEmission() const;

	BRDFSample sampleBRDF(double u1, double u2, Ray &ray, Vec3 intersectionPoint, Vec3 normal) const;
};
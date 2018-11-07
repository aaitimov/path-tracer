#pragma once
#include <memory>
#include "color.h"
#include "geometry.h"
#include "random.h"

enum BRDFType {
	DIFFUSE, SPECULAR
};

struct BRDFSample {
	Ray reflected;
	Color brdf;
	double pdf;
	double u1;
	double u2;

	BRDFSample(Ray reflected_, Color brdf_, double pdf_);
	BRDFSample(double u1_, double u2_, Ray reflected_, Color brdf_, double pdf_);
};

class Material {

private:
	Color mColor;
	BRDFType mBrdfType;
	Color mEmission;

public:
	Material();
	Material(Color color, BRDFType brdfType, Color emission);
	Material(const Material&);

	Color getColor() const;
	BRDFType getBRDFType() const;
	Color getEmission() const;

	std::unique_ptr<BRDFSample> sampleBRDF(double u1, double u2, Ray& ray, Vec3 intersectionPoint, Vec3 normal);
};
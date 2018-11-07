#include <cmath>
#include <algorithm>
#include <iostream>
#include "sample.h"
#include "material.h"

BRDFSample::BRDFSample(Ray reflected_, Color brdf_, double pdf_) : reflected(reflected_), brdf(brdf_), pdf(pdf_) {}

BRDFSample::BRDFSample(double u1_, double u2_, Ray reflected_, Color brdf_, double pdf_) :
	u1(u1_), u2(u2_), reflected(reflected_), brdf(brdf_), pdf(pdf_) {}

Material::Material() : color(0, 0, 0), brdfType(DIFFUSE), emission(0, 0, 0) {}

Material::Material(Color color, BRDFType brdfType, Color emission) :
	mColor(color), mBrdfType(brdfType), mEmission(emission_) {}

Material::Material(const Material& other) {
	color = other.color;
	brdfType = other.brdfType;
	emission = other.emission;
}

Color Material::getColor() const {
	return color;
}

BRDFType Material::getBRDFType() const {
	return brdfType;
}

Color Material::getEmission() const {
	return emission;
}

std::unique_ptr<BRDFSample> Material::sampleBRDF(double u1, double u2, Ray& ray, Vec3 intersectionPoint, Vec3 normal) {
	if (brdfType == DIFFUSE) {
		Vec3 sample = cosineWeightedHemisphereSample(u1, u2);
		Vec3 newDirection = sampleToWorldCoordinates(sample, normal);
		Ray reflected(intersectionPoint, normalize(newDirection));

		return std::unique_ptr<BRDFSample>(new BRDFSample(u1, u2, reflected, color / M_PI, dot(reflected.direction, normal) / M_PI));
	}
	else if (brdfType == SPECULAR) {
		Ray reflected(intersectionPoint, normalize(ray.direction - normal * dot(normal, ray.direction) * 2));
		return std::unique_ptr<BRDFSample>(new BRDFSample(reflected, color / dot(reflected.direction, normal), 1));
	}
}
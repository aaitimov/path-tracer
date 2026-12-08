#include <cmath>
#include "sample.h"

/*
Implementation of this is based on the description from the book by
Matt Pharr and Greg Humphreys "Physically based rendering", 2010, page 663.
*/
Vec3f uniformHemisphereSample(float u1, float u2)
{
	float cosTheta = u1;
	float sinTheta = std::sqrt(1.0 - cosTheta * cosTheta);
	float phi = u2 * 2 * kPi;
	return Vec3f(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
}

// cosineWeightedHemisphereSample and sampleToWorldCoordinates wrap cosineWeightedHemisphere and
// toWorld in shaders/brdf.slang (the wrappers are in shaders.cpp), so that the CPU and GPU share
// them.

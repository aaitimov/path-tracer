#include <cmath>
#include <algorithm>
#include "sample.h"
#include "random.h"

/*
Implementation of this is based on the description from the book by
Matt Pharr and Greg Humphreys "Physically based rendering", 2010, page 663.
*/
Vec3f uniformHemisphereSample(float u1, float u2)
{
	float cosTheta = u1;
	float sinTheta = std::sqrt(1.0 - cosTheta * cosTheta);
	float phi = u2 * 2 * M_PI;
	return Vec3f(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
}

/*
Implementation of this is based on the description from the book by 
Matt Pharr and Greg Humphreys "Physically based rendering", 2010, page 668.
*/
Vec3f cosineWeightedHemisphereSample(float u1, float u2)
{
	float r = std::sqrt(u1);
	float theta = u2 * 2 * M_PI;
	float x = r * std::cos(theta);
	float y = std::sqrt(1 - r * r);
	float z = r * std::sin(theta);
	return Vec3f(x, y, z);
}

Vec3f sampleToWorldCoordinates(const Vec3f &sample, const Vec3f &normal)
{
	Vec3f xAxis, zAxis;
	if (std::abs(normal.x) > std::abs(normal.y))
	{
		zAxis = Vec3f(normal.z, 0, -normal.x) / sqrtf(normal.x * normal.x + normal.z * normal.z);
	}
	else
	{
		zAxis = Vec3f(0, -normal.z, normal.y) / sqrtf(normal.y * normal.y + normal.z * normal.z);
	}
	xAxis = cross(normal, zAxis);
	return xAxis * sample.x + normal * sample.y + zAxis * sample.z;
}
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
	float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
	float phi = u2 * 2 * M_PI;
	return Vec3f(sinTheta * cos(phi), cosTheta, sinTheta * sin(phi));
}

/*
Implementation of this is based on the description from the book by 
Matt Pharr and Greg Humphreys "Physically based rendering", 2010, page 668.
*/
Vec3f cosineWeightedHemisphereSample(float u1, float u2)
{
	float r = sqrt(u1);
	float theta = u2 * 2 * M_PI;
	float x = r * cos(theta);
	float y = sqrt(1 - r * r);
	float z = r * sin(theta);
	return Vec3f(x, y, z);
}

Vec3f sampleToWorldCoordinates(const Vec3f &sample, const Vec3f &normal)
{
	Vec3f tangent = normalize(
		cross(
			abs(normal.x) > abs(normal.y)
				? Vec3f(normal.z, 0, -normal.x)
				: Vec3f(0, -normal.z, normal.y),
			normal));
	Vec3f bitangent = cross(normal, tangent);
	return tangent * sample.x + normal * sample.y + bitangent * sample.z;
}
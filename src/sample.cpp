#include <cmath>
#include <algorithm>
#include "sample.h"
#include "random.h"

/*
Implementation of this is based on the description from the book by
Matt Pharr and Greg Humphreys "Physically based rendering", 2010, page 663.
*/
Vec3 uniformHemisphereSample(double u1, double u2) {
	double cosTheta = u1;
	double sinTheta = sqrt(1.0 - cosTheta * cosTheta);
	double phi = u2 * 2 * M_PI;
	return Vec3(sinTheta * cos(phi), cosTheta, sinTheta * sin(phi));
}

/*
Implementation of this is based on the description from the book by 
Matt Pharr and Greg Humphreys "Physically based rendering", 2010, page 668.
*/
Vec3 cosineWeightedHemisphereSample(double u1, double u2) {
	double r = sqrt(u1);
	double theta = u2 * 2 * M_PI;
	double x = r * cos(theta);
	double y = sqrt(1 - r * r);
	double z = r * sin(theta);
	return Vec3(x, y, z);
}

Vec3 sampleToWorldCoordinates(Vec3 sample, Vec3 normal) {
	Vec3 tangent = normalize(cross(abs(normal.x) > abs(normal.y) ? Vec3(normal.z, 0, -normal.x) : Vec3(0, -normal.z, normal.y), normal));
	Vec3 bitangent = cross(normal, tangent);
	return tangent * sample.x + normal * sample.y + bitangent * sample.z;
}
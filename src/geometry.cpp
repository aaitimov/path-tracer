#pragma once
#include <cmath>
#include <algorithm>
#include <iostream>
#include "geometry.h"

Vec3::Vec3() : x(0), y(0), z(0) {}

Vec3::Vec3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

Vec3 Vec3::operator+(const Vec3 &b) const
{
	return Vec3(x + b.x, y + b.y, z + b.z);
}

Vec3 Vec3::operator-(const Vec3 &b) const
{
	return Vec3(x - b.x, y - b.y, z - b.z);
}

Vec3 Vec3::operator*(double b) const
{
	return Vec3(x * b, y * b, z * b);
}

Vec3 Vec3::operator/(double b) const
{
	return Vec3(x / b, y / b, z / b);
}

double Vec3::magnitude() const
{
	return sqrt(x * x + y * y + z * z);
}

bool Vec3::isZero() const
{
	return x == 0 && y == 0 && z == 0;
}

Vec3 normalize(Vec3 v)
{
	return v * (1 / sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
}

Vec3 cross(Vec3 v1, Vec3 v2)
{
	return Vec3(
		v1.y * v2.z - v1.z * v2.y,
		v1.z * v2.x - v1.x * v2.z,
		v1.x * v2.y - v1.y * v2.x);
}

double dot(Vec3 v1, Vec3 v2)
{
	return v1.x * v2.x + v1.y * v2.y + v1.z * v2.z;
}

Ray::Ray(Vec3 o, Vec3 d) : origin(o), direction(d) {}

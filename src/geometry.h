#pragma once
#include "color.h"

struct Vec3
{
	double x;
	double y;
	double z;

	Vec3();
	Vec3(double x_, double y_, double z_);

	Vec3 operator+(const Vec3 &b) const;
	
	Vec3 operator-(const Vec3 &b) const;
	
	Vec3 operator*(double b) const;
	
	Vec3 operator/(double b) const;
	
	double magnitude() const;
	
	bool isZero() const;
};

Vec3 normalize(Vec3 v);
Vec3 cross(Vec3 v1, Vec3 v2);
double dot(Vec3 v1, Vec3 v2);

struct Ray
{
	Vec3 origin;
	Vec3 direction;

	Ray(Vec3 origin_, Vec3 direction_);
};
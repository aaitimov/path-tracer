#pragma once
#include "color.h"

struct Vec3
{
	float x;
	float y;
	float z;

	Vec3();
	Vec3(float x, float y, float z);

	Vec3 operator+(const Vec3 &b) const;
	
	Vec3 operator-(const Vec3 &b) const;
	
	Vec3 operator*(float b) const;
	
	Vec3 operator/(float b) const;
	
	float magnitude() const;
	
	bool isZero() const;
};

Vec3 normalize(Vec3 v);

Vec3 cross(Vec3 v1, Vec3 v2);

float dot(Vec3 v1, Vec3 v2);

struct Ray
{
	Vec3 origin;
	Vec3 direction;

	Ray(Vec3 origin_, Vec3 direction_);
};
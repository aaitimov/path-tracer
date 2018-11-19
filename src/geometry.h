#pragma once
#include <iostream>
#include <cmath>

template <typename T>
class Vec3
{
  public:
	T x;
	T y;
	T z;

	Vec3() : x(0), y(0), z(0) {}

	Vec3(T x, T y, T z) : x(x), y(y), z(z) {}

	Vec3 operator+(const Vec3 &b) const
	{
		return Vec3(x + b.x, y + b.y, z + b.z);
	}

	Vec3 operator-(const Vec3 &b) const
	{
		return Vec3(x - b.x, y - b.y, z - b.z);
	}

	Vec3 operator*(T b) const
	{
		return Vec3<T>(x * b, y * b, z * b);
	}

	Vec3 operator/(T b) const
	{
		return Vec3(x / b, y / b, z / b);
	}

	T norm() const
	{
		return x * x + y * y + z * z;
	}

	T magnitude() const
	{
		return std::sqrt(norm());
	}

	bool isZero() const
	{
		return x == 0 && y == 0 && z == 0;
	}
};

template <typename T>
Vec3<T> normalize(const Vec3<T> &v)
{
	return v * (1 / v.magnitude());
}

template <typename T>
Vec3<T> cross(const Vec3<T> &v1, const Vec3<T> &v2)
{
	return Vec3<T>(
		v1.y * v2.z - v1.z * v2.y,
		v1.z * v2.x - v1.x * v2.z,
		v1.x * v2.y - v1.y * v2.x);
}

template <typename T>
T dot(const Vec3<T> &v1, const Vec3<T> &v2)
{
	return v1.x * v2.x + v1.y * v2.y + v1.z * v2.z;
}

template <typename T>
T absDot(const Vec3<T> &v1, const Vec3<T> &v2)
{
	return std::abs(dot(v1, v2));
}

template <typename T>
std::ostream &operator<<(std::ostream &stream, const Vec3<T> &v)
{
    stream << "(x: " << v.x
           << "; y: " << v.y
           << "; z: " << v.z
           << ")";
    return stream;
}

typedef Vec3<float> Vec3f;

struct Ray
{
	Vec3f origin;
	Vec3f direction;

	Ray() {}

	Ray(const Vec3f &origin, const Vec3f &direction)
		: origin(origin), direction(normalize(direction)) {}
};
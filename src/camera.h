#pragma once
#include "geometry.h"

class Camera
{
private:
	Point3f m_position;
	Vec3f m_forward;
	Vec3f m_up;
	Vec3f m_right;
	unsigned m_width;
	unsigned m_height;
	float m_fov;
	float m_aspectRatio;
	float m_tanHalfFov;

public:
	Camera(Point3f position, Point3f target, Vec3f up, float fov, unsigned width, unsigned height);

	Ray generateRay(float x, float y) const;

	unsigned width() const;

	unsigned height() const;
};

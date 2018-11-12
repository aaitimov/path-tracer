#pragma once
#include "geometry.h"

class Camera
{
private:
	Vec3f m_position;
	Vec3f m_direction;
	Vec3f m_up;
	Vec3f m_right;
	unsigned m_width;
	unsigned m_height;
	float m_fov;
	float m_aspectRatio;

public:
	Camera(Vec3f position, Vec3f target, Vec3f up, float fov, unsigned width, unsigned height);

	Ray generateRay(float x, float y) const;

	const Vec3f &getPosition() const;

	const Vec3f &getDirection() const;

	unsigned getWidth() const;

	unsigned getHeight() const;
};
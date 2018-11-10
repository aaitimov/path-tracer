#pragma once
#include "geometry.h"

class Camera
{
private:
	Vec3 m_position;
	Vec3 m_direction;
	Vec3 m_up;
	Vec3 m_right;
	unsigned m_width;
	unsigned m_height;
	float m_fov;
	float m_aspectRatio;

public:
	Camera(Vec3 position, Vec3 target, Vec3 up, float fov, unsigned width, unsigned height);

	Ray generateRay(float x, float y) const;

	const Vec3 &getPosition() const;

	const Vec3 &getDirection() const;

	unsigned getWidth() const;

	unsigned getHeight() const;
};
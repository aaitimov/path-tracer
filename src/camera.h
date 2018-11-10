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
	double m_fov;
	double m_aspectRatio;

  public:
	Camera(Vec3 position, Vec3 target, Vec3 up, double fov, unsigned width, unsigned height);

	Ray generateRay(double x, double y) const;

	const Vec3 &getPosition() const;

	const Vec3 &getDirection() const;

	unsigned getWidth() const;

	unsigned getHeight() const;
};
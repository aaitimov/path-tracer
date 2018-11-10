#include "camera.h"
#include <cmath>

Camera::Camera(Vec3 position, Vec3 target, Vec3 up, double fov, unsigned width, unsigned height)
	: m_position(position), m_up(up), m_fov(fov), m_width(width), m_height(height)
{
	m_aspectRatio = 1.0 * m_width / m_height;
	m_direction = normalize(target - position);
	m_right = normalize(cross(m_direction, m_up));
	m_up = normalize(cross(m_right, m_direction));
}

Ray Camera::generateRay(double x, double y) const
{
	double tanHalfFov = tan(m_fov * 0.5 * M_PI / 180.0);
	Vec3 xdir = m_right * tanHalfFov * m_aspectRatio;
	Vec3 ydir = m_up * tanHalfFov;
	Vec3 rayDirection = normalize(
		xdir * (x / m_width - 0.5) +
		ydir * (y / m_height - 0.5) +
		m_direction);
	return Ray(m_position, rayDirection);
}

const Vec3 &Camera::getPosition() const
{
	return m_position;
}

const Vec3 &Camera::getDirection() const
{
	return m_direction;
}

unsigned Camera::getWidth() const
{
	return m_width;
}

unsigned Camera::getHeight() const
{
	return m_height;
}
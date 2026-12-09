#include "camera.h"
#include <cmath>
#include <stdexcept>

Camera::Camera(Point3f position, Point3f target, Vec3f up, float fov, unsigned width,
			   unsigned height)
	: m_position(position), m_width(width), m_height(height), m_fov(fov)
{
	m_aspectRatio = 1.0f * m_width / m_height;
	m_tanHalfFov = std::tan(glm::radians(m_fov) * 0.5f);
	Vec3f toCamera = position - target;
	if (lengthSquared(toCamera) == 0.f)
	{
		throw std::invalid_argument("Camera position and target must differ");
	}
	m_forward = normalize(toCamera);
	// Orthonormal basis. 'right' must be normalised: cross(up, forward) is only unit length when
	// the view direction is perpendicular to 'up'.
	Vec3f right = cross(up, m_forward);
	if (lengthSquared(right) < 1e-12f)
	{
		throw std::invalid_argument(
			"Camera up vector must not be zero or parallel to the view direction");
	}
	m_right = normalize(right);
	m_up = cross(m_forward, m_right);
}

unsigned Camera::width() const
{
	return m_width;
}

unsigned Camera::height() const
{
	return m_height;
}

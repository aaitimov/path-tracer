#include "camera.h"
#include <cmath>

Camera::Camera(Vec3f position, Vec3f target, Vec3f up, float fov, unsigned width, unsigned height)
	: m_position(position), m_fov(fov), m_width(width), m_height(height)
{
	m_aspectRatio = 1.0f * m_width / m_height;
	m_forward = normalize(position - target);
	// Orthonormal basis. 'right' must be normalised: cross(up, forward) is only unit length when the
	// view direction is perpendicular to 'up'.
	m_right = normalize(cross(up, m_forward));
	m_up = cross(m_forward, m_right);
}

inline float deg2rad(float deg)
{
	return deg * M_PI / 180.0f;
}

Ray Camera::generateRay(float x, float y) const
{
	float tanHalfFov = tanf(deg2rad(m_fov * 0.5));

	float xScreen = (2.f * (x + 0.5f) / m_width - 1.f) * tanHalfFov * m_aspectRatio;
	float yScreen = (1.f - 2.f * (y + 0.5f) / m_height) * tanHalfFov;

	// m_forward points from the target back towards the camera, so the view direction is -m_forward.
	Vec3f rayDirection = m_right * xScreen + m_up * yScreen - m_forward;

	// Camera coordinates: position = (0,0,0); direction = (0,0,-1); up = (0,1,0); right = (1,0,0);
	//
	// screenPoint (xScreen, yScreen - 1);
	// rayDirection = screenPoint - position;
	// transform to world coordinates;
	return Ray(m_position, normalize(rayDirection));
}

unsigned Camera::getWidth() const
{
	return m_width;
}

unsigned Camera::getHeight() const
{
	return m_height;
}

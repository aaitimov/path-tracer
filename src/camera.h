#pragma once
#include "geometry.h"

class Camera
{
private:
	// Up to m_height, the layout of CameraData in shaders/camera.slang (checked in
	// src/shaders.cpp), which reads the camera in place.
	Point3f m_position;
	float m_tanHalfFov = 0.f; // of the vertical field of view
	Vec3f m_right;
	float m_aspectRatio = 0.f;
	Vec3f m_up;
	unsigned m_width;
	Vec3f m_forward; // from the target back towards the camera: the view direction is -m_forward
	unsigned m_height;
	float m_fov;
	friend struct ShaderLayout;

public:
	Camera(Point3f position, Point3f target, Vec3f up, float fov, unsigned width, unsigned height);

	/* The ray through image point (x, y), where whole numbers are pixel centres and y grows
	 * downwards. Written in shaders/camera.slang; defined in src/shaders.cpp. */
	Ray generateRay(float x, float y) const;

	unsigned width() const;

	unsigned height() const;
};

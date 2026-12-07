#pragma once
#include "camera.h"
#include "geometry.h"
#include "scene_file.h"

/* A camera that moves on a sphere around a target point, the way a 3D viewer's mouse controls do.
 * It holds no pixels and knows nothing about windows: a viewer feeds it mouse movements and asks
 * it for a Camera. Directions follow docs/conventions.md (right-handed).
 *
 * The mouse moves the scene as if it were grabbed: dragging right turns the scene towards the
 * right of the image (the camera moves the other way round the target), dragging down turns it
 * down. */
class OrbitCamera
{
private:
	struct State
	{
		Point3f target;
		float distance;
		float yaw;	 // radians around the world up axis, 0 at the start
		float pitch; // radians above the horizontal plane through the target
	};

	State m_initial;
	State m_state;
	Vec3f m_up;	  // world up, unit length
	Vec3f m_zero; // horizontal unit vector the camera starts on (yaw 0)
	Vec3f m_side; // cross(up, zero): the direction a positive yaw moves the camera towards
	float m_fov;  // vertical field of view, degrees

	Vec3f offset() const; // from the target to the camera

public:
	/* Starts where `initial` puts the camera. Throws std::invalid_argument if the position and
	 * target coincide or `up` is zero. */
	explicit OrbitCamera(const CameraSettings &initial);

	/* Mouse drag by this many pixels: turns the camera around the target. The pitch stops short of
	 * straight up and down. */
	void orbit(float dxPixels, float dyPixels);

	/* Mouse drag by this many pixels: slides the camera and its target sideways and up/down so the
	 * scene follows the mouse. `viewportHeight` is the image height in pixels. */
	void pan(float dxPixels, float dyPixels, unsigned viewportHeight);

	/* Mouse wheel: positive moves towards the target, negative away (10% per step). */
	void zoom(float steps);

	/* Back to where it started. */
	void reset();

	Camera camera(unsigned width, unsigned height) const;

	Point3f position() const;

	const Point3f &target() const;

	float distance() const;
};

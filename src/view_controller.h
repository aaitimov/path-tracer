#pragma once
#include <cstdint>
#include "camera.h"
#include "orbit_camera.h"
#include "scene_file.h"

/* The decisions behind an interactive viewer, with no window in it: what the mouse does to the
 * camera, and at what size to render. While the camera is moving the image is rendered small so
 * that it follows the mouse smoothly; a moment after it stops it is rendered at full size and
 * refined. Time is passed in (milliseconds from any starting point) so that this can be tested. */
class ViewController
{
private:
	OrbitCamera m_orbit;
	unsigned m_width; // size of the window
	unsigned m_height;
	unsigned m_renderWidth = 0; // size the last frame() asked for; 0 before the first
	unsigned m_renderHeight = 0;
	bool m_dirty = true;
	bool m_everMoved = false;
	std::uint64_t m_lastMove = 0;

	void moved(std::uint64_t now);

public:
	/* A render is this many times smaller in each direction while moving. */
	static constexpr unsigned kPreviewScale = 4;
	/* The camera counts as moving until this long after the last input. */
	static constexpr std::uint64_t kSettleMilliseconds = 150;

	ViewController(const CameraSettings &initial, unsigned width, unsigned height);

	/* Left mouse drag by (dx, dy) pixels: orbit. */
	void orbit(float dx, float dy, std::uint64_t now);

	/* Shift + left drag, or middle or right drag: slide the view. */
	void pan(float dx, float dy, std::uint64_t now);

	/* Mouse wheel. */
	void zoom(float steps, std::uint64_t now);

	/* Back to the starting view. */
	void reset(std::uint64_t now);

	/* The window changed size. */
	void resize(unsigned width, unsigned height);

	/* True while the camera is moving, and for kSettleMilliseconds after. */
	bool moving(std::uint64_t now) const;

	struct Frame
	{
		Camera camera; // what to render, at the size to render it
		bool restart;  // the camera or the size changed: the renderer must start over
		bool preview;  // it is the small, moving-camera size
	};

	/* What to render now. Call it once per frame. */
	Frame frame(std::uint64_t now);
};

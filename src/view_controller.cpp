#include "view_controller.h"
#include <algorithm>

ViewController::ViewController(const CameraSettings &initial, unsigned width, unsigned height)
	: m_orbit(initial), m_width(width), m_height(height)
{
}

void ViewController::moved(std::uint64_t now)
{
	m_dirty = true;
	m_everMoved = true;
	m_lastMove = now;
}

void ViewController::orbit(float dx, float dy, std::uint64_t now)
{
	m_orbit.orbit(dx, dy);
	moved(now);
}

void ViewController::pan(float dx, float dy, std::uint64_t now)
{
	m_orbit.pan(dx, dy, m_height);
	moved(now);
}

void ViewController::zoom(float steps, std::uint64_t now)
{
	m_orbit.zoom(steps);
	moved(now);
}

void ViewController::reset(std::uint64_t now)
{
	m_orbit.reset();
	moved(now);
}

void ViewController::resize(unsigned width, unsigned height)
{
	if (width != m_width || height != m_height)
	{
		m_width = width;
		m_height = height;
		m_dirty = true;
	}
}

bool ViewController::moving(std::uint64_t now) const
{
	return m_everMoved && now - m_lastMove < kSettleMilliseconds;
}

ViewController::Frame ViewController::frame(std::uint64_t now)
{
	const bool preview = moving(now);
	const unsigned width = preview ? std::max(1u, m_width / kPreviewScale) : m_width;
	const unsigned height = preview ? std::max(1u, m_height / kPreviewScale) : m_height;
	// A change of size restarts the accumulation just as a moved camera does.
	const bool restart = m_dirty || width != m_renderWidth || height != m_renderHeight;
	m_dirty = false;
	m_renderWidth = width;
	m_renderHeight = height;
	return {m_orbit.camera(width, height), restart, preview};
}

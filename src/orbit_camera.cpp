#include "orbit_camera.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace
{
constexpr float kRadiansPerPixel = 0.005f;
// Short of 90 degrees, where the view direction would be parallel to up.
constexpr float kMaxPitch = 1.553343f; // 89 degrees
constexpr float kZoomFactor = 0.9f;
constexpr float kMinDistanceRatio = 0.01f; // of the starting distance
constexpr float kMaxDistanceRatio = 100.f;
} // namespace

OrbitCamera::OrbitCamera(const CameraSettings &initial) : m_fov(initial.fov)
{
	if (lengthSquared(initial.up) == 0.f)
	{
		throw std::invalid_argument("The camera up vector must not be zero");
	}
	const Vec3f toCamera = initial.position - initial.target;
	const float distance = glm::length(toCamera);
	if (!(distance > 0.f))
	{
		throw std::invalid_argument("Camera position and target must differ");
	}
	m_up = glm::normalize(initial.up);

	// yaw 0 is the direction the camera starts in, flattened onto the horizontal plane. Looking
	// straight along the up axis has no such direction, so any horizontal one will do.
	const float height = glm::dot(toCamera, m_up);
	Vec3f flat = toCamera - m_up * height;
	if (lengthSquared(flat) < 1e-10f * distance * distance)
	{
		const Vec3f other = std::abs(m_up.x) < 0.9f ? Vec3f(1.f, 0.f, 0.f) : Vec3f(0.f, 1.f, 0.f);
		flat = glm::cross(m_up, other);
	}
	m_zero = glm::normalize(flat);
	m_side = glm::cross(m_up, m_zero);

	m_initial.target = initial.target;
	m_initial.distance = distance;
	m_initial.yaw = 0.f;
	m_initial.pitch = std::asin(std::clamp(height / distance, -1.f, 1.f));
	m_state = m_initial;
}

Vec3f OrbitCamera::offset() const
{
	const float horizontal = std::cos(m_state.pitch);
	return (m_zero * std::cos(m_state.yaw) + m_side * std::sin(m_state.yaw)) * horizontal *
			   m_state.distance +
		   m_up * (std::sin(m_state.pitch) * m_state.distance);
}

void OrbitCamera::orbit(float dxPixels, float dyPixels)
{
	// The camera goes round the other way from the mouse, so the scene follows it.
	m_state.yaw -= dxPixels * kRadiansPerPixel;
	m_state.pitch = std::clamp(m_state.pitch + dyPixels * kRadiansPerPixel, -kMaxPitch, kMaxPitch);
}

void OrbitCamera::pan(float dxPixels, float dyPixels, unsigned viewportHeight)
{
	if (viewportHeight == 0)
	{
		return;
	}
	const Vec3f back = glm::normalize(offset());
	const Vec3f right = glm::normalize(glm::cross(m_up, back)); // as in Camera
	const Vec3f up = glm::cross(back, right);
	// The size of one pixel on the plane through the target.
	const float perPixel = 2.f * std::tan(glm::radians(m_fov) * 0.5f) * m_state.distance /
						   static_cast<float>(viewportHeight);
	m_state.target += (up * dyPixels - right * dxPixels) * perPixel;
}

void OrbitCamera::zoom(float steps)
{
	const float distance = m_state.distance * std::pow(kZoomFactor, steps);
	m_state.distance = std::clamp(distance, m_initial.distance * kMinDistanceRatio,
								  m_initial.distance * kMaxDistanceRatio);
}

void OrbitCamera::reset()
{
	m_state = m_initial;
}

Camera OrbitCamera::camera(unsigned width, unsigned height) const
{
	return Camera(position(), m_state.target, m_up, m_fov, width, height);
}

Point3f OrbitCamera::position() const
{
	return m_state.target + offset();
}

const Point3f &OrbitCamera::target() const
{
	return m_state.target;
}

float OrbitCamera::distance() const
{
	return m_state.distance;
}

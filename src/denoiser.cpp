#include <OpenImageDenoise/oidn.hpp>
#include <cstddef>
#include <stdexcept>
#include "denoiser.h"

namespace
{
void check(oidn::DeviceRef &device)
{
	const char *message = nullptr;
	if (device.getError(message) != oidn::Error::None)
	{
		throw std::runtime_error(std::string("denoising failed: ") +
								 (message != nullptr ? message : "no reason given"));
	}
}
} // namespace

struct Denoiser::State
{
	oidn::DeviceRef device;
	oidn::FilterRef filter;
	// OIDN's own buffers (in GPU memory where it runs on a GPU), kept between calls and remade when
	// the image size changes.
	oidn::BufferRef color, albedo, normal, output;
	unsigned width = 0, height = 0;
	Quality quality = Quality::High;
};

Denoiser::Denoiser(Quality quality) : m_state(std::make_unique<State>())
{
	m_state->quality = quality;
	m_state->device = oidn::newDevice(); // the best one OIDN finds: a GPU if it supports one
	m_state->device.commit();
	check(m_state->device);
}

Denoiser::~Denoiser() = default;

bool Denoiser::available()
{
	return true;
}

void Denoiser::denoise(const Image &color, const Image &albedo, const Image &normal, Image &output)
{
	const unsigned width = color.width();
	const unsigned height = color.height();
	for (const Image *image : {&albedo, &normal, static_cast<const Image *>(&output)})
	{
		if (image->width() != width || image->height() != height)
		{
			throw std::invalid_argument("the images to denoise must all have the same size");
		}
	}
	// An image is 3 floats per pixel, which is OIDN's Float3 (src/shaders.cpp checks Color).
	const std::size_t bytes = std::size_t(width) * height * sizeof(Color);
	State &s = *m_state;
	if (!s.filter || s.width != width || s.height != height)
	{
		s.color = s.device.newBuffer(bytes);
		s.albedo = s.device.newBuffer(bytes);
		s.normal = s.device.newBuffer(bytes);
		s.output = s.device.newBuffer(bytes);
		s.filter = s.device.newFilter("RT"); // the filter for path-traced images
		s.filter.setImage("color", s.color, oidn::Format::Float3, width, height);
		s.filter.setImage("albedo", s.albedo, oidn::Format::Float3, width, height);
		s.filter.setImage("normal", s.normal, oidn::Format::Float3, width, height);
		s.filter.setImage("output", s.output, oidn::Format::Float3, width, height);
		s.filter.set("hdr", true);		// linear light, not limited to [0, 1]
		s.filter.set("cleanAux", true); // albedo and normal have no noise
		s.filter.set("quality",
					 s.quality == Quality::Fast ? oidn::Quality::Fast : oidn::Quality::High);
		s.filter.commit();
		check(s.device);
		s.width = width;
		s.height = height;
	}
	s.color.write(0, bytes, color.data());
	s.albedo.write(0, bytes, albedo.data());
	s.normal.write(0, bytes, normal.data());
	s.filter.execute();
	check(s.device);
	s.output.read(0, bytes, output.data());
}

void Denoiser::setQuality(Quality quality)
{
	if (quality == m_state->quality)
	{
		return;
	}
	m_state->quality = quality;
	if (m_state->filter)
	{
		m_state->filter.set("quality",
							quality == Quality::Fast ? oidn::Quality::Fast : oidn::Quality::High);
		m_state->filter.commit();
		check(m_state->device);
	}
}

std::string Denoiser::device() const
{
	switch (m_state->device.get<oidn::DeviceType>("type"))
	{
	case oidn::DeviceType::Metal:
		return "Metal";
	case oidn::DeviceType::CUDA:
		return "CUDA";
	case oidn::DeviceType::HIP:
		return "HIP";
	case oidn::DeviceType::SYCL:
		return "SYCL";
	default:
		return "CPU";
	}
}

#include "renderer.h"
#include <random>
#include "gpu.h"
#include "shaders.h"

Renderer::Renderer(const Camera &camera, std::unique_ptr<Scene> scene)
	: m_image(std::make_unique<Image>(camera.width(), camera.height())), m_camera(camera),
	  m_scene(std::move(scene))
{
	std::random_device device;
	m_seed = (static_cast<std::uint64_t>(device()) << 32) | device();
}

// Here, where Gpu is a complete type.
Renderer::~Renderer() = default;
Renderer::Renderer(Renderer &&) noexcept = default;
Renderer &Renderer::operator=(Renderer &&) noexcept = default;

bool Renderer::useGpu(std::string &reason)
{
	m_gpu = makeGpu(m_scene->arrays(), reason);
	m_gpuFailure.clear();
	return m_gpu != nullptr;
}

void Renderer::useGpu(std::unique_ptr<Gpu> gpu)
{
	m_gpu = std::move(gpu);
	m_gpuFailure.clear();
}

const std::string &Renderer::gpuFailure() const
{
	return m_gpuFailure;
}

std::string Renderer::gpuName() const
{
	return m_gpu != nullptr ? m_gpu->name() : std::string();
}

void Renderer::setSeed(std::uint64_t seed)
{
	m_seed = seed;
	reset();
}

Rng Renderer::pixelRng(unsigned x, unsigned y, unsigned pass) const
{
	return Rng(m_seed, x, y, pass);
}

void Renderer::render(unsigned nSamples)
{
	if (nSamples == 0)
	{
		return;
	}
	const unsigned before = m_samples;
	const unsigned pass = m_passes;
	if (m_gpu != nullptr)
	{
		try
		{
			m_gpu->render(m_camera, m_seed, pass, before, nSamples, *m_image);
			m_samples += nSamples;
			++m_passes;
			return;
		}
		catch (const std::exception &failure)
		{
			// The image is as it was before the pass (Gpu::render promises that), so the CPU can
			// render the same pass instead.
			m_gpuFailure = failure.what();
			m_gpu.reset();
		}
	}
	const SceneArrays arrays = m_scene->arrays();
	m_image->forEach([&](unsigned x, unsigned y) {
		// A stream per pixel and pass, so the result does not depend on which thread renders it, or
		// when, and so a later pass draws new numbers instead of repeating the first one's.
		m_image->set(x, y,
					 renderPixelInScene(arrays, m_camera, x, y, before, nSamples, m_image->at(x, y),
										pixelRng(x, y, pass)));
	});
	m_samples += nSamples;
	++m_passes;
}

void Renderer::reset()
{
	m_image->clear();
	m_samples = 0;
	m_passes = 0;
}

void Renderer::setCamera(const Camera &camera)
{
	m_camera = camera;
	if (camera.width() != m_image->width() || camera.height() != m_image->height())
	{
		m_image = std::make_unique<Image>(camera.width(), camera.height());
	}
	reset();
}

unsigned Renderer::samples() const
{
	return m_samples;
}

Color Renderer::tracePath(const Ray &cameraRay, Rng &rng) const
{
	return tracePathInScene(m_scene->arrays(), cameraRay, rng);
}

const Image &Renderer::image() const
{
	return *m_image;
}

#include <algorithm>
#include "renderer.h"
#include "brdf.h"
#include "mis.h"
#include <random>

namespace
{
// Distance secondary rays start off the surface. Absolute, tuned for scenes of a few hundred units
// (float error at coordinates around 500 is about 6e-5); it should become scene-scale relative when
// scenes come from files.
constexpr float kSurfaceOffset = 1e-3f;

// A path is cut off after this many bounces. Russian roulette ends paths with probability 1 -
// throughput, which is 0 for a path whose throughput stays at 1 (white diffuse or mirror surfaces):
// one trapped in a closed white box would bounce forever and hang the render. Real paths are far
// shorter (the chance of surviving 1000 bounces with albedo 0.95 is around 1e-22), so this adds no
// visible bias.
constexpr unsigned kMaxPathDepth = 1000;
} // namespace

Renderer::Renderer(const Camera &camera, std::unique_ptr<Scene> scene)
	: m_image(std::make_unique<Image>(camera.width(), camera.height())), m_camera(camera),
	  m_scene(std::move(scene))
{
	std::random_device device;
	m_seed = (static_cast<std::uint64_t>(device()) << 32) | device();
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
	m_image->forEach([&](unsigned x, unsigned y) {
		// A stream per pixel and pass, so the result does not depend on which thread renders it, or
		// when, and so a later pass draws new numbers instead of repeating the first one's.
		Rng rng = pixelRng(x, y, pass);
		for (unsigned i = 1; i <= nSamples; i++)
		{
			// Sequenced explicitly: the evaluation order of function arguments is unspecified,
			// which would make images differ between compilers.
			float jitterX = rng.nextFloat();
			float jitterY = rng.nextFloat();
			// generateRay takes coordinates in which whole numbers are pixel centres, so the jitter
			// spans -0.5 to 0.5 around the centre of pixel (x, y).
			Ray ray = m_camera.generateRay(x + jitterX - 0.5f, y + jitterY - 0.5f);

			Color c = tracePath(ray, rng);
			// The running mean: this is sample number `before + i` of the pixel.
			const unsigned n = before + i;
			m_image->set(x, y, (m_image->at(x, y) * (n - 1) + c) / n);
		}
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

// The techniques used here (path tracing, next-event estimation, Russian roulette) and what to read
// about them are listed in docs/techniques.md.
Color Renderer::tracePath(const Ray &cameraRay, Rng &rng) const
{
	unsigned depth = 0;

	Ray ray = cameraRay;

	Color color(0.f, 0.f, 0.f);
	Color throughput(1.f, 1.f, 1.f);

	// Whether the last bounce was a delta (mirror) bounce; a camera ray counts as one. Emission
	// that light sampling could not have found is added in full after such a bounce.
	bool specularReflection = false;
	// The BRDF sampling pdf of the last bounce direction, for the MIS weight of an emitter it hits.
	float previousBrdfPdf = 0.f;

	while (depth < kMaxPathDepth)
	{
		auto intersection = m_scene->intersect(ray);
		if (!intersection.has_value())
		{
			return color;
		}

		// The hit point pushed slightly off the surface, on the side the ray arrived from (the
		// normal faces the ray). Secondary rays start here so float error cannot place their origin
		// behind the surface and make them hit the surface they just left.
		Point3f intersectionPoint =
			ray.origin + ray.direction * intersection->t + intersection->normal * kSurfaceOffset;
		const Normal3f &normal = intersection->normal;
		const Material &material = m_scene->material(intersection->material);
		const Vec3f wo = -ray.direction;

		if (!intersection->emission.isBlack())
		{
			if (depth == 0 || specularReflection)
			{
				color = color + throughput * intersection->emission;
			}
			else
			{
				// A bounce found a light, which light sampling could have found too: weight the two
				// strategies against each other (the light's side of this is in the block below).
				// The normal faces the ray, i.e. `from` (ray.origin, where light sampling would
				// have started from as well); for a light's emitting side it is the winding normal.
				const Point3f hitPoint = ray.origin + ray.direction * intersection->t;
				const float lightPdf =
					m_scene->lightPdfSolidAngle(ray.origin, hitPoint, intersection->normal);
				const float weight = powerHeuristic(previousBrdfPdf, lightPdf);
				color = color + throughput * intersection->emission * weight;
			}
		}

		specularReflection = isDelta(material);

		// Light sampling
		if (!specularReflection && m_scene->numberOfLights() > 0)
		{
			const LightSample light = m_scene->sampleLight(intersectionPoint, rng);
			const Vec3f &wi = light.ray.direction;

			// One-sided: a light behind the surface (cos <= 0) must not light it. This used |cos|.
			float cosSurface = dot(wi, normal);
			if (light.pdf > 0.0f && cosSurface > 0.0f && !light.emission.isBlack())
			{
				Color brdf = evalBrdf(material, wi, wo, normal) * cosSurface;
				// A point light cannot be hit by a bounce, so light sampling is its only strategy.
				const float weight =
					light.isDelta ? 1.f
								  : powerHeuristic(light.pdf, pdfBrdf(material, wi, wo, normal));
				color = color + throughput * light.emission * brdf * weight / light.pdf;
			}
		}

		// BRDF sampling
		const BrdfSample sample = [&] {
			if (specularReflection)
			{
				// A delta lobe has one possible direction and uses no random numbers.
				return sampleBrdf(material, wo, normal, 0.f, 0.f);
			}
			// Drawn in separate statements: as two function arguments their order would be
			// unspecified (clang evaluates left to right, gcc often right to left), so the same
			// seed would give a different image per compiler.
			const float u1 = rng.nextFloat();
			const float u2 = rng.nextFloat();
			return sampleBrdf(material, wo, normal, u1, u2);
		}();
		ray = Ray::withUnitDirection(intersectionPoint, sample.direction);
		previousBrdfPdf = sample.pdf;
		throughput = throughput * sample.f * absDot(normal, ray.direction) / sample.pdf;

		// Russian roulette
		float p = std::max(throughput.r, std::max(throughput.g, throughput.b));
		// A path that carries no light (for example a glossy reflection that went below the
		// surface) ends here; dividing by p = 0 below would give NaN.
		if (!(p > 0.f))
		{
			return color;
		}
		if (depth > 3)
		{
			if (rng.nextFloat() > p)
			{
				return color;
			}
			throughput = throughput / p;
		}
		depth++;
	}
	return color;
}

const Image &Renderer::image() const
{
	return *m_image;
}

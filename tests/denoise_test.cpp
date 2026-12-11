#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include "denoiser.h"
#include "renderer.h"
#include "test_scenes.h"

namespace
{
// In the range a display shows (values above 1 count as 1): the light itself is far brighter, and
// would swamp the rest.
double rmsError(const Image &a, const Image &b)
{
	double sum = 0.0;
	for (unsigned y = 0; y < a.height(); ++y)
	{
		for (unsigned x = 0; x < a.width(); ++x)
		{
			const Color &p = a.at(x, y);
			const Color &q = b.at(x, y);
			const auto shown = [](float v) { return double(std::min(v, 1.f)); };
			for (const double d :
				 {shown(p.r) - shown(q.r), shown(p.g) - shown(q.g), shown(p.b) - shown(q.b)})
			{
				sum += d * d;
			}
		}
	}
	return std::sqrt(sum / (3.0 * a.width() * a.height()));
}
} // namespace

TEST_CASE("denoise: the albedo and normal images show the surfaces the pixels see")
{
	const unsigned size = 128;
	Renderer renderer(cornellBoxCamera(size, size), cornellBoxScene());
	renderer.setSeed(1);
	renderer.render(4);
	// This pixel sees the floor, left of the short box: white (scenes/cornell.json), facing up.
	const unsigned floorX = size * 5 / 16;
	const unsigned floorY = size * 14 / 16;
	const Color floorAlbedo = renderer.albedo().at(floorX, floorY);
	const Color floorNormal = renderer.normal().at(floorX, floorY);
	CHECK(floorAlbedo.r == doctest::Approx(1.f));
	CHECK(floorAlbedo.g == doctest::Approx(1.f));
	CHECK(floorAlbedo.b == doctest::Approx(1.f));
	CHECK(floorNormal.g == doctest::Approx(1.f).epsilon(1e-4));
	// The corner sees past the box: nothing.
	CHECK(renderer.albedo().at(0, 0).isBlack());
	CHECK(renderer.normal().at(0, 0).isBlack());
	// Albedos stay in [0, 1], as OIDN requires.
	for (unsigned y = 0; y < size; ++y)
	{
		for (unsigned x = 0; x < size; ++x)
		{
			const Color a = renderer.albedo().at(x, y);
			CHECK(
				(a.r >= 0.f && a.r <= 1.f && a.g >= 0.f && a.g <= 1.f && a.b >= 0.f && a.b <= 1.f));
		}
	}

	// A new camera of another size: new images of its size.
	renderer.setCamera(cornellBoxCamera(20, 10));
	CHECK(renderer.albedo().width() == 20);
	CHECK(renderer.normal().height() == 10);
}

TEST_CASE("denoise: a pixel that sees the sky has albedo 1 and no normal, as a light does")
{
	// Nothing in view but the sky (the only triangle is behind the camera). Without a sky, a pixel
	// that sees nothing stays black: the Cornell box corner in the test above.
	auto scene = std::make_unique<Scene>();
	const MaterialId grey = scene->addMaterial(Material::diffuse(Color(0.5f, 0.5f, 0.5f)));
	scene->addMesh({Triangle(Point3f(0.f, 0.f, -2000.f), Point3f(1.f, 0.f, -2000.f),
							 Point3f(0.f, 1.f, -2000.f), grey)});
	scene->addPointLight({Point3f(0.f, 0.f, 0.f), 1.f, Color(1.f, 1.f, 1.f)});
	scene->setSky({Color(0.5f, 0.5f, 0.5f), Color(0.2f, 0.3f, 0.9f)});
	const unsigned size = 16;
	Renderer renderer(cornellBoxCamera(size, size), std::move(scene));
	renderer.setSeed(1);
	renderer.render(1);
	const Color albedo = renderer.albedo().at(size / 2, size / 2);
	CHECK(albedo.r == doctest::Approx(1.f));
	CHECK(albedo.b == doctest::Approx(1.f));
	CHECK(renderer.normal().at(size / 2, size / 2).isBlack());
}

TEST_CASE("denoise: a pixel that sees glass has albedo 1 and the glass's normal")
{
	// scenes/sunlit-room.json: the middle of the window, the inner of its two panes of thin glass,
	// facing the camera.
	// The pane is slightly green; glass gets albedo 1 all the same, as the OIDN manual suggests.
	LoadedScene loaded = loadSceneByName("sunlit-room");
	const unsigned size = 64;
	Renderer renderer(loaded.camera.makeCamera(size, size), std::move(loaded.scene));
	renderer.setSeed(1);
	renderer.render(1);
	const Color albedo = renderer.albedo().at(size * 29 / 64, size * 23 / 64);
	CHECK(albedo.r == doctest::Approx(1.f));
	CHECK(albedo.g == doctest::Approx(1.f));
	CHECK(albedo.b == doctest::Approx(1.f));
	// The panes face -z (just past z = 4, in the middle of the 15 cm opening), and the camera looks
	// at them from z < 4.
	CHECK(renderer.normal().at(size * 29 / 64, size * 23 / 64).b == doctest::Approx(-1.f));
}

TEST_CASE("denoise: the albedo seen in a mirror is that of the surface it reflects")
{
	// scenes/cornell-mirror-spheres.json: the two spheres are mirrors. Their pixels get the albedo
	// of what they reflect (the coloured walls among it), not one colour for the whole sphere.
	LoadedScene loaded = loadSceneByName("cornell-mirror-spheres");
	const unsigned size = 64;
	Renderer renderer(loaded.camera.makeCamera(size, size), std::move(loaded.scene));
	renderer.setSeed(1);
	renderer.render(1);
	bool sawRed = false;
	bool sawGreen = false;
	// The spheres are in the lower right quarter of the image.
	for (unsigned y = size / 2; y < size; ++y)
	{
		for (unsigned x = size / 2; x < size; ++x)
		{
			const Color a = renderer.albedo().at(x, y);
			// The walls are (0.67, 0.025, 0.025) and (0.025, 0.236, 0.025), tinted by the mirror.
			sawRed = sawRed || (a.r > 0.5f && a.g < 0.1f);
			sawGreen = sawGreen || (a.g > 0.15f && a.r < 0.1f);
		}
	}
	CHECK(sawRed);
	CHECK(sawGreen);
}

TEST_CASE("denoise: a denoised image is much closer to the converged one than the noisy one is")
{
	if (!Denoiser::available())
	{
		MESSAGE("skipped: this build has no denoiser");
		return;
	}
	const unsigned size = 64;
	Renderer noisy(cornellBoxCamera(size, size), cornellBoxScene());
	noisy.setSeed(1);
	noisy.render(4);
	Renderer reference(cornellBoxCamera(size, size), cornellBoxScene());
	reference.setSeed(2);
	reference.render(1024);

	Denoiser denoiser;
	Image denoised = noisy.image();
	denoiser.denoise(denoised, noisy.albedo(), noisy.normal(), denoised);
	CHECK_FALSE(denoiser.device().empty());
	const double before = rmsError(noisy.image(), reference.image());
	const double after = rmsError(denoised, reference.image());
	MESSAGE("RMS error: noisy ", before, ", denoised ", after);
	CHECK(after < 0.5 * before);

	// The albedo and normal images help: without them (black), edges blur and the error grows.
	const Image none(size, size);
	Image blind = noisy.image();
	denoiser.denoise(blind, none, none, blind);
	const double withoutFeatures = rmsError(blind, reference.image());
	MESSAGE("RMS error denoised without albedo and normal: ", withoutFeatures);
	CHECK(after < 0.9 * withoutFeatures);
}

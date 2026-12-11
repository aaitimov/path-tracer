#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "gpu.h"
#include "renderer.h"
#include "test_scenes.h"
#include "texture.h"

/* The GPU renderer (src/gpu.h) runs the same Slang code as the CPU, with the same random numbers. A
 * path takes the same turns on both until float rounding, which differs (the GPU compiler may fuse
 * and reorder operations), sends it another way; so the images agree closely, but not bit for bit.
 * Where this build or machine has no GPU (other systems than macOS, or a CI machine without one),
 * the tests check that and stop; where it has one, failing to use it (say, a kernel that does not
 * compile) fails them. */

namespace
{
Renderer renderer(const std::string &scene, unsigned size, std::uint64_t seed)
{
	LoadedScene loaded = loadSceneByName(scene);
	Renderer result(loaded.camera.makeCamera(size, size), std::move(loaded.scene));
	result.setSeed(seed);
	return result;
}

double sum(const Image &image)
{
	double total = 0.0;
	for (unsigned y = 0; y < image.height(); ++y)
	{
		for (unsigned x = 0; x < image.width(); ++x)
		{
			const Color &c = image.at(x, y);
			total += c.r + c.g + c.b;
		}
	}
	return total;
}

// The share of pixels whose channels agree to within 1e-4, relative to the value (or absolute,
// below 1).
double agreeing(const Image &a, const Image &b)
{
	unsigned count = 0;
	for (unsigned y = 0; y < a.height(); ++y)
	{
		for (unsigned x = 0; x < a.width(); ++x)
		{
			const Color &p = a.at(x, y);
			const Color &q = b.at(x, y);
			bool close = true;
			for (const auto &[u, v] : {std::pair{p.r, q.r}, {p.g, q.g}, {p.b, q.b}})
			{
				close = close && std::fabs(u - v) <= 1e-4f * std::fmax(1.f, std::fabs(u));
			}
			count += close ? 1 : 0;
		}
	}
	return static_cast<double>(count) / (a.width() * a.height());
}

// Most pixels of the GPU's image agree with the CPU's to float rounding; the rest took another turn
// somewhere and are another estimate of the same pixel. Checks first that the GPU rendered it: had
// it failed, the renderer would have fallen back to the CPU, whose image agrees trivially.
void checkAgreement(const Renderer &cpu, const Renderer &gpu)
{
	CHECK(gpu.gpuFailure().empty());
	CHECK_FALSE(gpu.gpuName().empty());
	CHECK(agreeing(cpu.image(), gpu.image()) > 0.85);
}

// Switches the renderer to the GPU and returns true, or returns false if this build or machine
// has none. A GPU that is there but cannot be used fails the test.
bool haveGpu(Renderer &r)
{
	std::string reason;
	const bool used = r.useGpu(reason);
	if (!hasGpuDevice())
	{
		MESSAGE("no GPU, so nothing to compare: " << reason);
		CHECK_FALSE(used);
		CHECK_FALSE(reason.empty());
		CHECK(r.gpuName().empty());
		return false;
	}
	INFO("reason: " << reason);
	REQUIRE(used);
	return true;
}

// A GPU that fails every pass, as a real one may (a reset, a job stopped by the system).
class FailingGpu : public Gpu
{
public:
	void render(const Camera &, std::uint64_t, unsigned, unsigned, Image &) override
	{
		throw std::runtime_error("the GPU failed: test");
	}

	std::string name() const override
	{
		return "failing";
	}
};
} // namespace

TEST_CASE("gpu: every scene renders as on the CPU, up to float rounding")
{
	for (const std::string scene :
		 {"cornell", "cornell-mirror-spheres", "cornell-glass", "cornell-glossy", "cornell-plastic",
		  "cornell-teapot", "sunlit-room", "sunlit-room-sunset"})
	{
		CAPTURE(scene);
		Renderer cpu = renderer(scene, 64, 7);
		Renderer gpu = renderer(scene, 64, 7);
		if (!haveGpu(gpu))
		{
			return;
		}
		CHECK_FALSE(gpu.gpuName().empty());
		// Several passes of a few samples, as the viewer renders.
		for (unsigned samples : {1u, 3u, 4u})
		{
			cpu.render(samples);
			gpu.render(samples);
		}
		CHECK(gpu.samples() == 8);
		checkAgreement(cpu, gpu);
		CHECK(sum(gpu.image()) == doctest::Approx(sum(cpu.image())).epsilon(0.01));
	}
}

namespace
{
// A sphere of triangles (an octahedron, each face split into 4^levels) with smooth normals: the
// direction from the centre at each vertex. Leaning normals across each face, so every hit reads
// and interpolates the shading data.
void addSmoothSphere(Scene &scene, const Point3f &centre, float radius, MaterialId material)
{
	std::vector<std::array<Vec3f, 3>> faces;
	const Vec3f x(1.f, 0.f, 0.f), y(0.f, 1.f, 0.f), z(0.f, 0.f, 1.f);
	for (const Vec3f &sx : {x, -x})
	{
		for (const Vec3f &sy : {y, -y})
		{
			for (const Vec3f &sz : {z, -z})
			{
				// Counter-clockwise seen from outside.
				const bool flip = (sx.x * sy.y * sz.z) < 0.f;
				faces.push_back(flip ? std::array<Vec3f, 3>{sx, sz, sy}
									 : std::array<Vec3f, 3>{sx, sy, sz});
			}
		}
	}
	for (int level = 0; level < 3; ++level)
	{
		std::vector<std::array<Vec3f, 3>> finer;
		for (const auto &[a, b, c] : faces)
		{
			const Vec3f ab = glm::normalize(a + b), bc = glm::normalize(b + c),
						ca = glm::normalize(c + a);
			finer.push_back({a, ab, ca});
			finer.push_back({ab, b, bc});
			finer.push_back({ca, bc, c});
			finer.push_back({ab, bc, ca});
		}
		faces = finer;
	}
	std::vector<Triangle> triangles;
	std::vector<TriangleShading> shading;
	for (const auto &[a, b, c] : faces)
	{
		triangles.emplace_back(centre + radius * a, centre + radius * b, centre + radius * c,
							   material);
		shading.emplace_back(
			std::array<Normal3f, 3>{a, b, c},
			std::array<TexCoord, 3>{TexCoord(0.f), TexCoord(1.f, 0.f), TexCoord(0.f, 1.f)});
	}
	scene.addMesh(triangles, shading);
}
} // namespace

TEST_CASE("gpu: analytic spheres render as on the CPU")
{
	// No scene file makes analytic spheres (glTF has only meshes), so add them in code: the
	// Cornell box with a mirror, a glass, a metal and a plastic sphere, the mirror where the old
	// mirror-spheres scene had it (seen near its silhouette, tests/sphere_test.cpp).
	const auto make = [] {
		LoadedScene loaded = loadSceneByName("cornell");
		Scene &scene = *loaded.scene;
		const MaterialId mirror = scene.addMaterial(Material::mirror(Color(1.f, 1.f, 1.f)));
		const MaterialId glass = scene.addMaterial(Material::glass(Color(1.f, 1.f, 1.f), 1.5f));
		const MaterialId metal = scene.addMaterial(Material::glossy(Color(0.9f, 0.7f, 0.3f), 0.2f));
		const MaterialId plastic =
			scene.addMaterial(Material::plastic(Color(0.2f, 0.3f, 0.8f), 0.1f));
		scene.addSphere(Sphere(Point3f(240.f, 55.f, 225.f), 55.f, mirror));
		scene.addSphere(Sphere(Point3f(400.f, 100.f, 300.f), 90.f, glass));
		scene.addSphere(Sphere(Point3f(140.f, 200.f, 380.f), 60.f, metal));
		scene.addSphere(Sphere(Point3f(380.f, 330.f, 200.f), 50.f, plastic));
		Renderer result(loaded.camera.makeCamera(64, 64), std::move(loaded.scene));
		result.setSeed(13);
		return result;
	};
	Renderer cpu = make();
	Renderer gpu = make();
	if (!haveGpu(gpu))
	{
		return;
	}
	cpu.render(8);
	gpu.render(8);
	checkAgreement(cpu, gpu);
	CHECK(sum(gpu.image()) == doctest::Approx(sum(cpu.image())).epsilon(0.01));
}

TEST_CASE("gpu: smooth-shaded meshes render as on the CPU")
{
	// The Cornell box with a smooth glass ball and a smooth diffuse one.
	const auto make = [] {
		LoadedScene loaded = loadSceneByName("cornell");
		const MaterialId glass =
			loaded.scene->addMaterial(Material::glass(Color(1.f, 1.f, 1.f), 1.5f));
		const MaterialId white =
			loaded.scene->addMaterial(Material::diffuse(Color(0.8f, 0.8f, 0.8f)));
		addSmoothSphere(*loaded.scene, Point3f(400.f, 100.f, 300.f), 90.f, glass);
		addSmoothSphere(*loaded.scene, Point3f(180.f, 260.f, 250.f), 70.f, white);
		Renderer result(loaded.camera.makeCamera(64, 64), std::move(loaded.scene));
		result.setSeed(11);
		return result;
	};
	Renderer cpu = make();
	Renderer gpu = make();
	if (!haveGpu(gpu))
	{
		return;
	}
	cpu.render(8);
	gpu.render(8);
	checkAgreement(cpu, gpu);
	CHECK(sum(gpu.image()) == doctest::Approx(sum(cpu.image())).epsilon(0.01));
}

TEST_CASE("gpu: standard materials with metallic-roughness textures render as on the CPU")
{
	// Two smooth balls of glTF's material: one half metal, half dielectric, untextured; one whose
	// metalness and roughness come from a striped texture (alternating a rough dielectric and a
	// smooth metal), under a coloured base texture and with a normal map.
	const auto make = [] {
		LoadedScene loaded = loadSceneByName("cornell");
		Scene &scene = *loaded.scene;
		const TextureId stripes =
			scene.addTexture(Texture(4, 1, {0x0000ff00u, 0x00ff0000u, 0x00004000u, 0x00ff2000u}));
		const TextureId base =
			scene.addTexture(Texture(2, 2, {0x002080ffu, 0x00ff8020u, 0x0080ff80u, 0x00ffffffu}));
		const MaterialId blend =
			scene.addMaterial(Material::standard(Color(0.9f, 0.7f, 0.3f), 0.5f, 0.3f));
		// Bumps along u and v, from a 2 x 2 normal map.
		const TextureId bumps =
			scene.addTexture(Texture(2, 2, {0x00ff80c0u, 0x00ff8040u, 0x00ffc080u, 0x00ff4080u}));
		const MaterialId textured =
			scene.addMaterial(Material::standard(Color(1.f, 1.f, 1.f), 1.f, 1.f)
								  .withMetallicRoughness(stripes)
								  .textured(base)
								  .withNormalMap(bumps, 0.8f));
		addSmoothSphere(scene, Point3f(400.f, 100.f, 300.f), 90.f, blend);
		addSmoothSphere(scene, Point3f(180.f, 120.f, 250.f), 100.f, textured);
		// A small ball that glows in two colours, from an emissive texture: seen by bounces and
		// picked by light sampling at its texture coordinates.
		const TextureId glow = scene.addTexture(Texture(2, 1, {0x000040ffu, 0x00ff8000u}));
		const MaterialId lamp = scene.addMaterial(Material::diffuse(Color(0.f, 0.f, 0.f))
													  .emitting(Color(6.f, 6.f, 6.f))
													  .withEmissiveMap(glow));
		addSmoothSphere(scene, Point3f(300.f, 300.f, 150.f), 40.f, lamp);
		Renderer result(loaded.camera.makeCamera(64, 64), std::move(loaded.scene));
		result.setSeed(5);
		return result;
	};
	Renderer cpu = make();
	Renderer gpu = make();
	if (!haveGpu(gpu))
	{
		return;
	}
	cpu.render(8);
	gpu.render(8);
	checkAgreement(cpu, gpu);
	CHECK(sum(gpu.image()) == doctest::Approx(sum(cpu.image())).epsilon(0.01));
}

TEST_CASE("gpu: reset and a new camera size start again, as on the CPU")
{
	Renderer cpu = renderer("cornell", 32, 3);
	Renderer gpu = renderer("cornell", 32, 3);
	if (!haveGpu(gpu))
	{
		return;
	}
	gpu.render(2);
	gpu.reset();
	gpu.render(1);
	cpu.render(1);
	checkAgreement(cpu, gpu);

	// A bigger image needs a bigger buffer on the GPU, and a non-square one tests the row length.
	const Camera wide = loadSceneByName("cornell").camera.makeCamera(48, 20);
	cpu.setCamera(wide);
	gpu.setCamera(wide);
	cpu.render(2);
	gpu.render(2);
	CHECK(gpu.image().width() == 48);
	CHECK(gpu.image().height() == 20);
	checkAgreement(cpu, gpu);
}

TEST_CASE("gpu: a pass with many samples is split into GPU jobs, and still renders as on the CPU")
{
	// 64 x 64 pixels at 100 samples each is more than one GPU job takes (src/metal_gpu.mm), so the
	// pass runs as two chunks of samples, the second going on with each pixel's random stream where
	// the first left it.
	Renderer cpu = renderer("cornell", 64, 5);
	Renderer gpu = renderer("cornell", 64, 5);
	if (!haveGpu(gpu))
	{
		return;
	}
	cpu.render(100);
	gpu.render(100);
	checkAgreement(cpu, gpu);
	CHECK(sum(gpu.image()) == doctest::Approx(sum(cpu.image())).epsilon(0.01));
}

TEST_CASE("gpu: if the GPU fails, the pass and later ones render on the CPU")
{
	Renderer cpu = renderer("cornell", 16, 9);
	Renderer gpu = renderer("cornell", 16, 9);
	gpu.useGpu(std::make_unique<FailingGpu>());
	CHECK(gpu.gpuName() == "failing");
	CHECK(gpu.gpuFailure().empty());

	for (unsigned samples : {2u, 3u})
	{
		cpu.render(samples);
		gpu.render(samples);
	}
	CHECK(gpu.gpuName().empty());
	CHECK(gpu.gpuFailure() == "the GPU failed: test");
	CHECK(gpu.samples() == 5);
	// The same passes on the CPU, so the same image to the bit.
	for (unsigned y = 0; y < 16; ++y)
	{
		for (unsigned x = 0; x < 16; ++x)
		{
			CHECK(gpu.image().at(x, y).r == cpu.image().at(x, y).r);
			CHECK(gpu.image().at(x, y).g == cpu.image().at(x, y).g);
			CHECK(gpu.image().at(x, y).b == cpu.image().at(x, y).b);
		}
	}
}

TEST_CASE("gpu: an image with more pixels than GPU threads, so each thread renders several")
{
	// 256 x 256 = 65536 pixels, more than the GPU threads started per job (src/metal_gpu.mm).
	Renderer cpu = renderer("cornell-glossy", 256, 4);
	Renderer gpu = renderer("cornell-glossy", 256, 4);
	if (!haveGpu(gpu))
	{
		return;
	}
	for (int pass = 0; pass < 2; ++pass)
	{
		cpu.render(1);
		gpu.render(1);
	}
	checkAgreement(cpu, gpu);
	CHECK(sum(gpu.image()) == doctest::Approx(sum(cpu.image())).epsilon(0.01));
}

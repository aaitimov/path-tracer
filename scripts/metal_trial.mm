// TRIAL: runs shaders/primary_trial.slang on the Apple GPU and compares every pixel with the CPU.
// From the repository root, after a build in build/:
//   SLANG=build/_deps/slang-src
//   $SLANG/bin/slangc shaders/primary_trial.slang -target metal -entry main -stage compute \
//     -o build/primary_trial.metal
//   clang++ -std=c++17 -O3 -DNDEBUG -fobjc-arc scripts/metal_trial.mm -Isrc \
//     -Ibuild/_deps/glm-src -Lbuild -lpathtracer_core -framework Metal -framework Foundation \
//     -o build/metal-trial
//   build/metal-trial scenes/cornell.json 1024 [image.ppm]
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include "scene_file.h"

struct F4
{
	float x, y, z, w;
};

static float bits(std::uint32_t value)
{
	float f;
	std::memcpy(&f, &value, sizeof f);
	return f;
}

int main(int argc, char **argv)
{
	@autoreleasepool
	{
		if (argc < 3)
		{
			std::puts("usage: metal-trial SCENE SIZE [image.ppm]");
			return 2;
		}
		const unsigned size = static_cast<unsigned>(std::stoul(argv[2]));
		LoadedScene loaded = loadSceneFile(argv[1]);
		const Scene &scene = *loaded.scene;
		const CameraSettings &settings = loaded.camera;

		// The same basis as Camera's constructor.
		const Vec3f forward = normalize(settings.position - settings.target);
		const Vec3f right = normalize(cross(settings.up, forward));
		const Vec3f up = cross(forward, right);
		const float tanHalfFov = std::tan(glm::radians(settings.fov) * 0.5f);
		const Point3f &eye = settings.position;
		const float side = static_cast<float>(size);
		const std::vector<F4> camera = {{eye.x, eye.y, eye.z, side},
										{right.x, right.y, right.z, side},
										{up.x, up.y, up.z, tanHalfFov},
										{forward.x, forward.y, forward.z, 1.f}};

		std::vector<F4> triangles, nodes;
		for (const Triangle &t : scene.triangles())
		{
			const auto v = [](const Vec3f &p, float w) { return F4{p.x, p.y, p.z, w}; };
			triangles.push_back(v(t.a(), static_cast<float>(t.material())));
			triangles.push_back(v(t.e1(), 0));
			triangles.push_back(v(t.e2(), 0));
			triangles.push_back(v(t.normal(), 0));
		}
		const Bvh &bvh = scene.bvh();
		for (const auto &node : bvh.nodes())
		{
			nodes.push_back({node.box.min.x, node.box.min.y, node.box.min.z, bits(node.offset)});
			nodes.push_back({node.box.max.x, node.box.max.y, node.box.max.z,
							 bits(node.count | (std::uint32_t(node.axis) << 16))});
		}
		const std::vector<std::uint32_t> &order = bvh.order();
		if (order.size() != scene.triangles().size())
		{
			std::puts("this scene has spheres, which the trial leaves out");
			return 2;
		}

		const auto setupStart = std::chrono::steady_clock::now();
		id<MTLDevice> device = MTLCreateSystemDefaultDevice();
		if (!device)
		{
			std::puts("no Metal device");
			return 1;
		}
		NSError *error = nil;
		NSString *source = [NSString stringWithContentsOfFile:@"build/primary_trial.metal"
													 encoding:NSUTF8StringEncoding
														error:&error];
		MTLCompileOptions *options = [MTLCompileOptions new];
		options.mathMode = MTLMathModeSafe;
		id<MTLLibrary> library = [device newLibraryWithSource:source options:options error:&error];
		if (!library)
		{
			std::printf("compile: %s\n", error.localizedDescription.UTF8String);
			return 1;
		}
		id<MTLComputePipelineState> pipeline =
			[device newComputePipelineStateWithFunction:[library newFunctionWithName:@"main_0"]
												  error:&error];
		const auto upload = [&](const void *data, std::size_t bytes) {
			return [device newBufferWithBytes:data
									   length:bytes
									  options:MTLResourceStorageModeShared];
		};
		id<MTLBuffer> buffers[5] = {
			upload(camera.data(), camera.size() * sizeof(F4)),
			upload(triangles.data(), triangles.size() * sizeof(F4)),
			upload(nodes.data(), nodes.size() * sizeof(F4)),
			upload(order.data(), order.size() * sizeof(std::uint32_t)),
			[device newBufferWithLength:std::size_t(size) * size * 2 * sizeof(F4)
								options:MTLResourceStorageModeShared]};
		const double setupMs =
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - setupStart)
				.count();

		id<MTLCommandQueue> queue = [device newCommandQueue];
		double gpuMs = 1e30;
		for (int run = 0; run < 10; ++run)
		{
			id<MTLCommandBuffer> commands = [queue commandBuffer];
			id<MTLComputeCommandEncoder> encoder = [commands computeCommandEncoder];
			[encoder setComputePipelineState:pipeline];
			for (int i = 0; i < 5; ++i)
			{
				[encoder setBuffer:buffers[i] offset:0 atIndex:i];
			}
			[encoder dispatchThreads:MTLSizeMake(size, size, 1)
				threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
			[encoder endEncoding];
			[commands commit];
			[commands waitUntilCompleted];
			if (commands.status != MTLCommandBufferStatusCompleted)
			{
				std::printf("GPU: %s\n", commands.error.localizedDescription.UTF8String);
				return 1;
			}
			gpuMs = std::min(gpuMs, 1000.0 * (commands.GPUEndTime - commands.GPUStartTime));
		}

		const Camera cpuCamera = settings.makeCamera(size, size);
		std::vector<std::optional<Intersection>> cpu(std::size_t(size) * size);
		const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
		double cpuMs = 1e30;
		for (int run = 0; run < 3; ++run)
		{
			std::atomic<unsigned> nextRow{0};
			std::vector<std::thread> workers;
			const auto start = std::chrono::steady_clock::now();
			for (unsigned w = 0; w < threads; ++w)
			{
				workers.emplace_back([&] {
					for (unsigned y; (y = nextRow++) < size;)
					{
						for (unsigned x = 0; x < size; ++x)
						{
							const auto hit = scene.intersect(cpuCamera.generateRay(x, y));
							auto &out = cpu[std::size_t(y) * size + x];
							out.reset();
							if (hit)
							{
								out.emplace(*hit);
							}
						}
					}
				});
			}
			for (std::thread &worker : workers)
			{
				worker.join();
			}
			cpuMs = std::min(cpuMs, std::chrono::duration<double, std::milli>(
										std::chrono::steady_clock::now() - start)
										.count());
		}

		const F4 *gpu = static_cast<const F4 *>(buffers[4].contents);
		std::size_t hits = 0, hitMiss = 0, material = 0, normal = 0, far = 0;
		double worstT = 0, boxes = 0;
		for (std::size_t i = 0; i < cpu.size(); ++i)
		{
			const F4 &a = gpu[2 * i], &n = gpu[2 * i + 1];
			boxes += a.w;
			const bool gpuHit = a.x >= 0;
			if (gpuHit != cpu[i].has_value())
			{
				++hitMiss;
				continue;
			}
			if (!gpuHit)
			{
				continue;
			}
			++hits;
			const double dt = std::fabs(a.x - cpu[i]->t) / cpu[i]->t;
			worstT = std::max(worstT, dt);
			far += dt > 1e-4;
			material += static_cast<MaterialId>(a.y) != cpu[i]->material;
			normal += dot(Vec3f(n.x, n.y, n.z), cpu[i]->normal) < 0.999f;
		}
		// Pixels on the light panel (it lies in the ceiling): who sees the light there?
		std::size_t cpuLight = 0, gpuLight = 0;
		for (std::size_t i = 0; i < cpu.size(); ++i)
		{
			const bool g =
				gpu[2 * i].x >= 0 &&
				!scene.material(static_cast<MaterialId>(gpu[2 * i].y)).emission().isBlack();
			const bool c = cpu[i] && !scene.material(cpu[i]->material).emission().isBlack();
			cpuLight += c;
			gpuLight += g;
		}
		std::printf("  pixels that see the light: CPU %zu, GPU %zu\n", cpuLight, gpuLight);
		std::printf("%s on %s: %zu triangles, %ux%u\n", argv[1], device.name.UTF8String,
					scene.triangles().size(), size, size);
		std::printf(
			"  %zu hits; differing: hit/miss %zu, material %zu, normal %zu, t by over 1e-4: "
			"%zu (worst %.1e)\n",
			hits, hitMiss, material, normal, far, worstT);
		std::printf("  GPU %.2f ms, CPU (%u threads) %.2f ms; setup incl. shader compile %.0f ms; "
					"%.1f boxes per ray\n",
					gpuMs, threads, cpuMs, setupMs, boxes / cpu.size());

		if (argc > 3)
		{
			FILE *file = std::fopen(argv[3], "wb");
			std::fprintf(file, "P6 %u %u 255\n", size, size);
			for (std::size_t i = 0; i < cpu.size(); ++i)
			{
				const F4 &a = gpu[2 * i], &n = gpu[2 * i + 1];
				Color color = a.x >= 0 ? scene.material(static_cast<MaterialId>(a.y)).color()
									   : Color(0.f, 0.f, 0.f);
				// Shade by the angle to the viewer, so that the shape shows.
				const Ray ray = cpuCamera.generateRay(i % size, static_cast<float>(i / size));
				const float shade = std::fabs(dot(Vec3f(n.x, n.y, n.z), ray.direction));
				for (float channel : {color.r, color.g, color.b})
				{
					std::fputc(int(255.f * std::min(1.f, channel * shade)), file);
				}
			}
			std::fclose(file);
		}
	}
}

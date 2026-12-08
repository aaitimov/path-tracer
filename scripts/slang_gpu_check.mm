// TRIAL: runs the functions of shaders/brdf.slang on the Apple GPU and compares every result with
// the CPU's. From the repository root, after a build with -DPT_SLANG_BRDF=ON in build-slang/:
//   SLANG=build-slang/_deps/slang-src
//   $SLANG/bin/slangc shaders/brdf_trial.slang -target metal -entry main -stage compute \
//     -o build-slang/trial.metal
//   clang++ -std=c++17 -O2 -fobjc-arc scripts/slang_gpu_check.mm -Ibuild-slang/generated \
//     -I$SLANG/include -framework Metal -framework Foundation -o build-slang/gpu-check
//   (cd build-slang && ./gpu-check)
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include "brdf_slang.inc"

struct F4
{
	float x, y, z, w;
};
using V = Vector<float, 3>;

int main()
{
	@autoreleasepool
	{
		const unsigned n = 1u << 20;
		std::mt19937 gen(7);
		std::uniform_real_distribution<float> unit(0.f, 1.f), s(-1.f, 1.f);
		auto dir = [&] {
			for (;;)
			{
				float x = s(gen), y = s(gen), z = s(gen), l = x * x + y * y + z * z;
				if (l > 0.01f && l <= 1.f)
				{
					l = std::sqrt(l);
					return F4{x / l, y / l, z / l, 0.f};
				}
			}
		};
		auto above = [&](const F4 &nrm) {
			F4 d = dir();
			float c = d.x * nrm.x + d.y * nrm.y + d.z * nrm.z;
			if (c < 0)
			{
				d.x -= 2 * c * nrm.x;
				d.y -= 2 * c * nrm.y;
				d.z -= 2 * c * nrm.z;
			}
			return d;
		};
		std::vector<F4> in(4 * n), cpu(4 * n);
		for (unsigned i = 0; i < n; ++i)
		{
			F4 nrm = dir(), wo = above(nrm), wi = above(nrm);
			wo.w = unit(gen);
			nrm.w = unit(gen);
			const float roughness = 0.05f + 0.95f * unit(gen);
			wi.w = roughness * roughness;
			in[4 * i] = wo;
			in[4 * i + 1] = nrm;
			in[4 * i + 2] = wi;
			in[4 * i + 3] = F4{unit(gen), unit(gen), unit(gen), 0.f};

			const V o{wo.x, wo.y, wo.z}, m{nrm.x, nrm.y, nrm.z}, l{wi.x, wi.y, wi.z};
			const V c{in[4 * i + 3].x, in[4 * i + 3].y, in[4 * i + 3].z};
			const V ed = slangEvalDiffuse(c, l, m), sd = slangSampleDiffuse(m, wo.w, nrm.w);
			const V eg = slangEvalGlossy(c, wi.w, l, o, m),
					sg = slangSampleGlossy(wi.w, o, m, wo.w, nrm.w);
			cpu[4 * i] = F4{ed.x, ed.y, ed.z, slangPdfDiffuse(l, m)};
			cpu[4 * i + 1] = F4{sd.x, sd.y, sd.z, 0.f};
			cpu[4 * i + 2] = F4{eg.x, eg.y, eg.z, slangPdfGlossy(wi.w, l, o, m)};
			cpu[4 * i + 3] = F4{sg.x, sg.y, sg.z, 0.f};
		}

		id<MTLDevice> device = MTLCreateSystemDefaultDevice();
		if (!device)
		{
			std::puts("no Metal device");
			return 1;
		}
		NSError *error = nil;
		NSString *source = [NSString stringWithContentsOfFile:@"trial.metal"
													 encoding:NSUTF8StringEncoding
														error:&error];
		MTLCompileOptions *options = [MTLCompileOptions new];
		options.fastMathEnabled = NO;
		id<MTLLibrary> library = [device newLibraryWithSource:source options:options error:&error];
		if (!library)
		{
			std::printf("compile: %s\n", error.localizedDescription.UTF8String);
			return 1;
		}
		id<MTLComputePipelineState> pipeline =
			[device newComputePipelineStateWithFunction:[library newFunctionWithName:@"main_0"]
												  error:&error];
		id<MTLBuffer> inBuffer = [device newBufferWithBytes:in.data()
													 length:in.size() * sizeof(F4)
													options:MTLResourceStorageModeShared];
		id<MTLBuffer> outBuffer = [device newBufferWithLength:cpu.size() * sizeof(F4)
													  options:MTLResourceStorageModeShared];
		id<MTLCommandBuffer> commands = [[device newCommandQueue] commandBuffer];
		id<MTLComputeCommandEncoder> encoder = [commands computeCommandEncoder];
		[encoder setComputePipelineState:pipeline];
		[encoder setBuffer:inBuffer offset:0 atIndex:0];
		[encoder setBuffer:outBuffer offset:0 atIndex:1];
		[encoder dispatchThreadgroups:MTLSizeMake(n / 64, 1, 1)
				threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
		[encoder endEncoding];
		[commands commit];
		[commands waitUntilCompleted];

		std::printf("device: %s, %u cases, GPU time %.1f ms\n", device.name.UTF8String, n,
					1000.0 * (commands.GPUEndTime - commands.GPUStartTime));
		const F4 *gpu = static_cast<const F4 *>(outBuffer.contents);
		const char *names[4] = {"eval+pdf diffuse", "sample diffuse", "eval+pdf glossy",
								"sample glossy"};
		for (int k = 0; k < 4; ++k)
		{
			double worst = 0;
			unsigned long over3 = 0, over2 = 0, nonFinite = 0;
			for (unsigned i = 0; i < n; ++i)
			{
				const float *a = &cpu[4 * i + k].x, *b = &gpu[4 * i + k].x;
				double caseWorst = 0;
				for (int j = 0; j < 4; ++j)
				{
					if (!std::isfinite(a[j]) || !std::isfinite(b[j]))
					{
						++nonFinite;
						continue;
					}
					// relative to the size of the value, absolute below 1
					const double e =
						std::fabs(double(a[j]) - b[j]) / std::max(1.0, std::fabs(double(a[j])));
					caseWorst = std::max(caseWorst, e);
				}
				worst = std::max(worst, caseWorst);
				over3 += caseWorst > 1e-3;
				over2 += caseWorst > 1e-2;
			}
			std::printf(
				"%-18s worst %.2e   cases over 1e-3: %lu   over 1e-2: %lu   non-finite: %lu\n",
				names[k], worst, over3, over2, nonFinite);
		}
	}
}

#pragma once
#include <cstdint>

/* Random numbers for rendering: the C++ side of shaders/random.slang, so that the CPU and a GPU
 * draw the same numbers. A stream belongs to one sample of one pixel of a render with a given seed,
 * and draw number d is coordinate d of a point of a scrambled Sobol sequence: the samples of a
 * pixel are spread evenly in each dimension. There is no hidden state: what a pixel gets does not
 * depend on which thread renders it, or when. */
class Rng
{
private:
	std::uint32_t m_key[4];
	friend struct ShaderLayout; // src/shaders.cpp passes the key to the shaders

public:
	/* The stream of sample `sample` of pixel (x, y), counted from 0. */
	Rng(std::uint64_t seed, unsigned x, unsigned y, unsigned sample);

	/* A float in [0, 1): 1 itself is never returned. */
	float nextFloat();

	/* A whole number in [0, count), for count > 0. */
	unsigned nextIndex(unsigned count);

	/* The float nextFloat makes from 32 random bits (exposed for testing). */
	static float unitFloat(std::uint32_t bits);
};

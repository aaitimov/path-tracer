#pragma once
#include <cstdint>

/*
 * Random numbers. Every thread has its own generator, so there is no shared mutable state and no
 * locking. Seeding:
 *   - seed(s) sets the base seed and reseeds the calling thread (other threads are not affected);
 *   - seedForPixel(x, y) reseeds the calling thread from the base seed and a pixel, so what a pixel
 *     samples does not depend on which thread renders it or in what order. Renders with the same base
 *     seed are therefore identical regardless of scheduling.
 * Unseeded threads start from std::random_device.
 */
class Random
{
public:
	int nextInt(int min = 0, int max = 1) const;

	/* A float in [min, max): max itself is never returned. */
	float nextFloat(float min = 0.0, float max = 1.0f) const;

	/* Maps 64 random bits to a float in [min, max) (the mapping behind nextFloat, exposed for testing). */
	static float floatFromBits(std::uint64_t bits, float min, float max);

	/* Sets the base seed and reseeds the calling thread's generator. */
	static void seed(std::uint64_t s);

	/* Reseeds the calling thread's generator from the base seed and a pixel coordinate. */
	static void seedForPixel(unsigned x, unsigned y);
};

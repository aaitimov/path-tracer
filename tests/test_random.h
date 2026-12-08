#pragma once
#include <cstdint>

/*
 * Random numbers for making test data (random rays, points, scenes). The renderer itself does not
 * use these: it has its own streams (src/random.h). Every thread has its own generator; seed(s)
 * reseeds the calling thread's. Unseeded threads start from std::random_device.
 */
namespace rng
{
int nextInt(int min = 0, int max = 1);

/* A float in [min, max): max itself is never returned. */
float nextFloat(float min = 0.0, float max = 1.0f);

/* Maps 64 random bits to a float in [min, max) (the mapping behind nextFloat, exposed for testing).
 */
float floatFromBits(std::uint64_t bits, float min, float max);

/* Reseeds the calling thread's generator. */
void seed(std::uint64_t s);
} // namespace rng

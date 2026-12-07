#include "random.h"
#include <atomic>
#include <cmath>
#include <limits>
#include <random>

namespace
{
/*
 * SplitMix64: a tiny generator with O(1) seeding (reseeding mt19937 for every pixel would be
 * expensive) and good statistical quality for rendering. Satisfies UniformRandomBitGenerator.
 */
class SplitMix64
{
public:
	using result_type = std::uint64_t;

	explicit SplitMix64(std::uint64_t seed) : m_state(seed) {}

	static constexpr result_type min()
	{
		return 0;
	}
	static constexpr result_type max()
	{
		return std::numeric_limits<result_type>::max();
	}

	result_type operator()()
	{
		return mix(m_state += 0x9e3779b97f4a7c15ULL);
	}

	/* The SplitMix64 output function: a strong 64 bit mixer. */
	static std::uint64_t mix(std::uint64_t z)
	{
		z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
		z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
		return z ^ (z >> 31);
	}

	void seed(std::uint64_t seed)
	{
		m_state = seed;
	}

private:
	std::uint64_t m_state;
};

std::uint64_t randomDeviceSeed()
{
	std::random_device device;
	return (static_cast<std::uint64_t>(device()) << 32) | device();
}

std::atomic<std::uint64_t> &baseSeed()
{
	static std::atomic<std::uint64_t> seed{randomDeviceSeed()};
	return seed;
}

SplitMix64 &generator()
{
	thread_local SplitMix64 threadGenerator{randomDeviceSeed()};
	return threadGenerator;
}
} // namespace

float rng::floatFromBits(std::uint64_t bits, float min, float max)
{
	// 24 random bits are exactly the float's mantissa width, so this is a multiple of 2^-24 in [0,
	// 1 - 2^-24]. (std::uniform_real_distribution<float> can round up to exactly max, which broke
	// tests like `nextFloat() < p` for p = 1 and made cosine-weighted samples land on the
	// horizon.)
	const float unit = static_cast<float>(bits >> 40) * 0x1p-24f;
	const float value = min + (max - min) * unit;
	// min + (max - min) * unit can still round up to max for wide ranges.
	return value < max ? value : std::nextafter(max, min);
}

float rng::nextFloat(float min, float max)
{
	return floatFromBits(generator()(), min, max);
}

int rng::nextInt(int min, int max)
{
	std::uniform_int_distribution<int> dist(min, max);
	return dist(generator());
}

void rng::seed(std::uint64_t s)
{
	baseSeed().store(s);
	generator().seed(s);
}

void rng::seedForPixel(unsigned x, unsigned y, unsigned pass)
{
	// Fold the base seed, x and y through the mixer one after another, so different (seed, x, y)
	// triples do not collide and neighbouring pixels start from unrelated states.
	std::uint64_t state = SplitMix64::mix(
		baseSeed().load() + 0x9e3779b97f4a7c15ULL * (static_cast<std::uint64_t>(x) + 1));
	state = SplitMix64::mix(state ^ (0xc2b2ae3d27d4eb4fULL * (static_cast<std::uint64_t>(y) + 1)));
	if (pass != 0)
	{
		// Pass 0 skips this, so the first pass is seeded exactly as a whole render always was.
		state = SplitMix64::mix(state ^
								(0xd6e8feb86659fd93ULL * (static_cast<std::uint64_t>(pass) + 1)));
	}
	generator().seed(state);
}

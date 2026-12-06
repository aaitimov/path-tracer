#include "random.h"
#include <atomic>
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
		std::uint64_t z = (m_state += 0x9e3779b97f4a7c15ULL);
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

float Random::nextFloat(float min, float max) const
{
	std::uniform_real_distribution<float> dist(min, max);
	return dist(generator());
}

int Random::nextInt(int min, int max) const
{
	std::uniform_int_distribution<int> dist(min, max);
	return dist(generator());
}

double Random::nextDouble(double min, double max) const
{
	std::uniform_real_distribution<double> dist(min, max);
	return dist(generator());
}

void Random::seed(std::uint64_t s)
{
	baseSeed().store(s);
	generator().seed(s);
}

void Random::seedThread(std::uint64_t s)
{
	generator().seed(s);
}

void Random::seedForPixel(unsigned x, unsigned y)
{
	// Mix the base seed with the pixel so neighbouring pixels start from unrelated states.
	SplitMix64 mixer(baseSeed().load() ^ ((static_cast<std::uint64_t>(x) << 32) | y));
	generator().seed(mixer());
}

#include <random>
#include "random.h"
#include <ctime>

// NOLINTNEXTLINE(bugprone-throwing-static-initialization,bugprone-random-generator-seed): reworked in bug/threaded-rng-race
std::mt19937 Random::s_generator{static_cast<std::mt19937::result_type>(time(nullptr))};

float Random::nextFloat(float min, float max) const
{
	std::uniform_real_distribution<float> dist(min, max);
	return dist(s_generator);
}

int Random::nextInt(int min, int max) const
{
	std::uniform_int_distribution<int> dist(min, max);
	return dist(s_generator);
}

double Random::nextDouble(double min, double max) const
{
	std::uniform_real_distribution<double> dist(min, max);
	return dist(s_generator);
}

void Random::seed(long s)
{
	s_generator.seed(s);
}

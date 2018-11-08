#pragma once
#include <random>

class Random
{

  private:
	static std::mt19937 s_generator;

  public:
	double nextDouble(double min = 0.0, double max = 1.0) const;

	double nextInt(int min = 0, int max = 1) const;

	static void seed(long s);
};
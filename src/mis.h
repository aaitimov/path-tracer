#pragma once

/* Multiple importance sampling (see docs/techniques.md). A direction can be found by two
 * strategies, sampling a light and sampling the surface's BRDF, and the contributions of both are
 * added after being weighted so that the weights of all strategies that could have produced a
 * direction sum to 1.
 *
 * The power heuristic with exponent 2 (Veach 1995): the weight of a strategy whose pdf for the
 * direction is `pdf`, when the other strategy's pdf for it is `otherPdf`. */
inline float powerHeuristic(float pdf, float otherPdf)
{
	const float a = pdf * pdf;
	const float b = otherPdf * otherPdf;
	const float sum = a + b;
	return sum > 0.f ? a / sum : 0.f;
}

#include "color.h"
#include <iostream>

namespace
{
// Clamps to [0, 1]. A NaN (which compares false with everything) maps to 0.
float clamp01(float v)
{
	return !(v > 0.f) ? 0.f : (v > 1.f ? 1.f : v);
}
} // namespace

void Color::clamp()
{
	r = clamp01(r);
	g = clamp01(g);
	b = clamp01(b);
}

#pragma once
#include <utility>
#include "geometry.h"

Vec3f uniformHemisphereSample(float u1, float u2);

Vec3f cosineWeightedHemisphereSample(float u1, float u2);

Vec3f sampleToWorldCoordinates(const Vec3f &sample, const Normal3f &normal);

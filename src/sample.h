#pragma once
#include <utility>
#include "geometry.h"

Vec3 uniformHemisphereSample(float u1, float u2);

Vec3 cosineWeightedHemisphereSample(float u1, float u2);

Vec3 sampleToWorldCoordinates(Vec3 sample, Vec3 normal);
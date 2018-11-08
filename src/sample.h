#pragma once
#include <utility>
#include "geometry.h"

Vec3 uniformHemisphereSample(double u1, double u2);

Vec3 cosineWeightedHemisphereSample(double u1, double u2);

Vec3 sampleToWorldCoordinates(Vec3 sample, Vec3 normal);
#pragma once
#include <iosfwd>
#include <optional>

/*
 * Prompts for the number of samples per pixel and reads a positive whole number from `in`.
 * Invalid input (zero, negative, non-numeric, out of range) re-prompts. Returns nullopt when the
 * input ends before a valid number is read.
 */
std::optional<unsigned> readSampleCount(std::istream &in, std::ostream &out);

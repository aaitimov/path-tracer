#pragma once
#include <iosfwd>
#include <optional>

/*
 * Prompts for the number of samples per pixel and reads a positive whole number from `in`.
 * Each answer is a whole line holding a whole number in [1, 1000000] (surrounding whitespace is
 * ignored). Anything else, including trailing text, is rejected as a whole and re-prompts. Returns nullopt when the
 * input ends before a valid number is read.
 */
std::optional<unsigned> readSampleCount(std::istream &in, std::ostream &out);

#include "input.h"
#include <cctype>
#include <istream>
#include <ostream>
#include <string>

namespace
{
constexpr unsigned kMaxSamples = 1000000;

// Parses a whole line as a whole number in [1, kMaxSamples], ignoring surrounding whitespace.
std::optional<unsigned> parseSampleCount(const std::string &line)
{
	std::size_t begin = 0;
	std::size_t end = line.size();
	while (begin < end && std::isspace(static_cast<unsigned char>(line[begin])))
	{
		begin++;
	}
	while (end > begin && std::isspace(static_cast<unsigned char>(line[end - 1])))
	{
		end--;
	}
	if (begin == end)
	{
		return std::nullopt;
	}

	unsigned long value = 0;
	for (std::size_t i = begin; i < end; i++)
	{
		if (!std::isdigit(static_cast<unsigned char>(line[i])))
		{
			return std::nullopt;
		}
		value = value * 10 + static_cast<unsigned long>(line[i] - '0');
		if (value > kMaxSamples)
		{
			return std::nullopt;
		}
	}
	if (value == 0)
	{
		return std::nullopt;
	}
	return static_cast<unsigned>(value);
}
} // namespace

std::optional<unsigned> readSampleCount(std::istream &in, std::ostream &out)
{
	out << "Enter number of samples per pixel:" << '\n';
	std::string line;
	while (std::getline(in, line))
	{
		if (auto samples = parseSampleCount(line))
		{
			return samples;
		}
		out << "Number of samples per pixel must be a whole number between 1 and " << kMaxSamples << "." << '\n';
	}
	return std::nullopt;
}

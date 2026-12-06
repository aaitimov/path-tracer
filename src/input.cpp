#include "input.h"
#include <istream>
#include <limits>
#include <ostream>

std::optional<unsigned> readSampleCount(std::istream &in, std::ostream &out)
{
	out << "Enter number of samples per pixel:" << '\n';
	while (true)
	{
		long long value = 0;
		if (in >> value)
		{
			if (value > 0 && value <= std::numeric_limits<int>::max())
			{
				return static_cast<unsigned>(value);
			}
		}
		else if (in.eof())
		{
			return std::nullopt;
		}
		else
		{
			// Non-numeric or out of range: drop the rest of the line and ask again.
			in.clear();
			in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
		}
		out << "Number of samples per pixel must be a positive whole number." << '\n';
		if (!in)
		{
			return std::nullopt;
		}
	}
}

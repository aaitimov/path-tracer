#include "obj.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace
{
[[noreturn]] void fail(const std::string &source, unsigned line, const std::string &message)
{
	throw std::runtime_error(source + ", line " + std::to_string(line) + ": " + message);
}

float parseFloat(const std::string &token, const std::string &source, unsigned line)
{
	char *end = nullptr;
	const float value = std::strtof(token.c_str(), &end);
	if (end == token.c_str() || *end != '\0' || !std::isfinite(value))
	{
		fail(source, line, "'" + token + "' is not a finite number");
	}
	return value;
}

/* Parses the position index of a face corner (`i`, `i/t`, `i//n` or `i/t/n`) into a 0-based vertex
 * index. */
unsigned parseCorner(const std::string &token, std::size_t vertexCount, const std::string &source,
					 unsigned line)
{
	const std::string indexText = token.substr(0, token.find('/'));
	long index = 0;
	const char *first = indexText.data();
	const char *last = first + indexText.size();
	const auto result = std::from_chars(first, last, index);
	if (result.ec == std::errc::result_out_of_range)
	{
		fail(source, line, "vertex index '" + indexText + "' is out of range");
	}
	if (indexText.empty() || result.ec != std::errc() || result.ptr != last)
	{
		fail(source, line, "'" + token + "' is not a vertex index");
	}
	const long count = static_cast<long>(vertexCount);
	const long zeroBased = index < 0 ? count + index : index - 1;
	if (index == 0 || zeroBased < 0 || zeroBased >= count)
	{
		fail(source, line,
			 "vertex index " + std::to_string(index) + " is out of range (" +
				 std::to_string(count) + " vertices defined so far)");
	}
	return static_cast<unsigned>(zeroBased);
}
} // namespace

ObjData parseObj(std::istream &in, const std::string &source)
{
	ObjData data;
	std::string currentName; // the usemtl name in force; empty before any usemtl
	int currentMaterial =
		ObjData::kNoMaterial; // its index in materialNames, once a face has used it
	std::string text;
	unsigned lineNumber = 0;
	while (std::getline(in, text))
	{
		++lineNumber;
		text = text.substr(0, text.find('#'));
		std::istringstream line(text);
		std::string keyword;
		if (!(line >> keyword))
		{
			continue;
		}
		std::vector<std::string> args;
		for (std::string arg; line >> arg;)
		{
			args.push_back(arg);
		}

		if (keyword == "v")
		{
			if (args.size() != 3 && args.size() != 4)
			{
				fail(source, lineNumber, "a vertex needs 3 coordinates (and an optional w)");
			}
			data.positions.emplace_back(parseFloat(args[0], source, lineNumber),
										parseFloat(args[1], source, lineNumber),
										parseFloat(args[2], source, lineNumber));
			if (args.size() == 4)
			{
				parseFloat(args[3], source, lineNumber);
			}
		}
		else if (keyword == "usemtl")
		{
			if (args.empty())
			{
				fail(source, lineNumber, "usemtl needs a material name");
			}
			std::string name = args[0];
			for (std::size_t i = 1; i < args.size(); ++i)
			{
				name += " " + args[i]; // names may contain spaces
			}
			// A name is recorded only once a face uses it, so materialNames lists what the faces
			// actually use.
			currentName = name;
			currentMaterial = ObjData::kNoMaterial;
		}
		else if (keyword == "f")
		{
			if (args.size() < 3)
			{
				fail(source, lineNumber, "a face needs at least 3 vertices");
			}
			std::vector<unsigned> corners;
			corners.reserve(args.size());
			for (const std::string &arg : args)
			{
				corners.push_back(parseCorner(arg, data.positions.size(), source, lineNumber));
			}
			if (!currentName.empty() && currentMaterial == ObjData::kNoMaterial)
			{
				const auto known =
					std::find(data.materialNames.begin(), data.materialNames.end(), currentName);
				if (known == data.materialNames.end())
				{
					data.materialNames.push_back(currentName);
					currentMaterial = static_cast<int>(data.materialNames.size() - 1);
				}
				else
				{
					currentMaterial = static_cast<int>(known - data.materialNames.begin());
				}
			}
			for (std::size_t i = 2; i < corners.size(); ++i)
			{
				data.triangles.push_back({corners[0], corners[i - 1], corners[i]});
				data.triangleMaterials.push_back(currentMaterial);
			}
		}
	}
	return data;
}

ObjData loadObjFile(const std::string &path)
{
	std::ifstream in(path);
	if (!in)
	{
		throw std::runtime_error("Could not open " + path);
	}
	return parseObj(in, path);
}

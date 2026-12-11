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

/* A 1-based (or negative, counting back) index of a face corner into a list of `count` items
 * defined so far, as a 0-based index. `what` names the list in errors. */
unsigned parseIndex(const std::string &text, std::size_t count, const char *what,
					const std::string &token, const std::string &source, unsigned line)
{
	long index = 0;
	const char *first = text.data();
	const char *last = first + text.size();
	const auto result = std::from_chars(first, last, index);
	if (result.ec == std::errc::result_out_of_range)
	{
		fail(source, line, std::string(what) + " index '" + text + "' is out of range");
	}
	if (text.empty() || result.ec != std::errc() || result.ptr != last)
	{
		fail(source, line, "'" + token + "' is not a " + what + " index");
	}
	const long total = static_cast<long>(count);
	const long zeroBased = index < 0 ? total + index : index - 1;
	if (index == 0 || zeroBased < 0 || zeroBased >= total)
	{
		fail(source, line,
			 std::string(what) + " index " + std::to_string(index) + " is out of range (" +
				 std::to_string(total) + " defined so far)");
	}
	return static_cast<unsigned>(zeroBased);
}

struct Corner
{
	unsigned position;
	int texCoord; // ObjData::kNone if not given
	int normal;
};

/* A face corner: `i`, `i/t`, `i//n` or `i/t/n`. */
Corner parseCorner(const std::string &token, const ObjData &data, const std::string &source,
				   unsigned line)
{
	const std::size_t slash1 = token.find('/');
	const std::size_t slash2 =
		slash1 == std::string::npos ? std::string::npos : token.find('/', slash1 + 1);
	Corner corner{};
	corner.position =
		parseIndex(token.substr(0, slash1), data.positions.size(), "vertex", token, source, line);
	corner.texCoord = ObjData::kNone;
	corner.normal = ObjData::kNone;
	if (slash1 != std::string::npos)
	{
		const std::string t = token.substr(
			slash1 + 1, slash2 == std::string::npos ? std::string::npos : slash2 - slash1 - 1);
		if (!t.empty())
		{
			corner.texCoord = static_cast<int>(
				parseIndex(t, data.texCoords.size(), "texture coordinate", token, source, line));
		}
		else if (slash2 == std::string::npos)
		{
			fail(source, line, "'" + token + "' has an empty texture coordinate index");
		}
	}
	if (slash2 != std::string::npos)
	{
		const unsigned normal = parseIndex(token.substr(slash2 + 1), data.normals.size(), "normal",
										   token, source, line);
		// A zero normal (see `vn` in parseObj) counts as none.
		corner.normal =
			data.normals[normal] == Normal3f(0.f) ? ObjData::kNone : static_cast<int>(normal);
	}
	return corner;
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
		else if (keyword == "vn")
		{
			if (args.size() != 3)
			{
				fail(source, lineNumber, "a normal needs 3 coordinates");
			}
			const Normal3f n(parseFloat(args[0], source, lineNumber),
							 parseFloat(args[1], source, lineNumber),
							 parseFloat(args[2], source, lineNumber));
			// Exporters write a zero normal for a degenerate face: kept as zero, so that corners
			// that use it count as having none, rather than rejecting the file.
			const float length = glm::length(n);
			data.normals.push_back(length > 0.f && std::isfinite(length) ? n / length
																		 : Normal3f(0.f));
		}
		else if (keyword == "vt")
		{
			if (args.empty() || args.size() > 3)
			{
				fail(source, lineNumber, "texture coordinates need 1 to 3 numbers");
			}
			const float u = parseFloat(args[0], source, lineNumber);
			const float v = args.size() > 1 ? parseFloat(args[1], source, lineNumber) : 0.f;
			if (args.size() == 3)
			{
				parseFloat(args[2], source, lineNumber);
			}
			data.texCoords.emplace_back(u, v);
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
			std::vector<Corner> corners;
			corners.reserve(args.size());
			for (const std::string &arg : args)
			{
				corners.push_back(parseCorner(arg, data, source, lineNumber));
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
				const Corner &c0 = corners[0];
				const Corner &c1 = corners[i - 1];
				const Corner &c2 = corners[i];
				data.triangles.push_back({c0.position, c1.position, c2.position});
				data.triangleNormals.push_back({c0.normal, c1.normal, c2.normal});
				data.triangleTexCoords.push_back({c0.texCoord, c1.texCoord, c2.texCoord});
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

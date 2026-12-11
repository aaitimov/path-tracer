// The implementation of cgltf (Johannes Kuhlmann, MIT), the glTF reader behind loadGltfFile, and
// extrasNumbers, which uses the JSON parser inside it (jsmn, whose functions are static). Its
// own file, so that its code is compiled once and not linted.
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "gltf_extras.h"

namespace
{
// The index of the token after token i and all the tokens inside it (a key's value is inside
// the key).
int skipToken(const std::vector<jsmntok_t> &tokens, int i)
{
	int next = i + 1;
	for (int k = 0; k < tokens[i].size; ++k)
	{
		next = skipToken(tokens, next);
	}
	return next;
}

// The value of key `key` in the object at token `object`, or -1.
int member(const char *json, const std::vector<jsmntok_t> &tokens, int object,
		   const std::string &key)
{
	if (object < 0 || tokens[object].type != JSMN_OBJECT)
	{
		return -1;
	}
	int at = object + 1;
	for (int k = 0; k < tokens[object].size; ++k)
	{
		const jsmntok_t &name = tokens[at];
		if (name.type == JSMN_STRING &&
			static_cast<std::size_t>(name.end - name.start) == key.size() &&
			std::strncmp(json + name.start, key.c_str(), key.size()) == 0)
		{
			return at + 1;
		}
		at = skipToken(tokens, at);
	}
	return -1;
}
} // namespace

std::vector<double> extrasNumbers(const char *json, const std::vector<std::string> &path)
{
	if (json == nullptr)
	{
		return {};
	}
	const std::size_t length = std::strlen(json);
	jsmn_parser parser;
	jsmn_init(&parser);
	const int count = jsmn_parse(&parser, json, length, nullptr, 0);
	if (count <= 0)
	{
		return {};
	}
	std::vector<jsmntok_t> tokens(static_cast<std::size_t>(count));
	jsmn_init(&parser);
	if (jsmn_parse(&parser, json, length, tokens.data(), tokens.size()) != count)
	{
		return {};
	}
	int at = 0;
	for (const std::string &key : path)
	{
		at = member(json, tokens, at, key);
	}
	if (at < 0 || tokens[at].type != JSMN_ARRAY)
	{
		return {};
	}
	std::vector<double> numbers;
	int element = at + 1;
	for (int k = 0; k < tokens[at].size; ++k)
	{
		const jsmntok_t &token = tokens[element];
		if (token.type != JSMN_PRIMITIVE)
		{
			return {};
		}
		const std::string text(json + token.start,
							   static_cast<std::size_t>(token.end - token.start));
		char *end = nullptr;
		const double value = std::strtod(text.c_str(), &end);
		if (text.empty() || end != text.c_str() + text.size())
		{
			return {}; // true, false or null
		}
		numbers.push_back(value);
		element = skipToken(tokens, element);
	}
	return numbers;
}

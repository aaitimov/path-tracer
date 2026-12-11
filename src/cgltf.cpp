// The implementation of cgltf (Johannes Kuhlmann, MIT), the glTF reader behind loadGltfFile, and
// jsonTokens, a thin wrapper of the JSON parser inside it (jsmn, whose functions are static). Its
// own file, so that its code is compiled once and not linted; keep jsonTokens a plain copy.
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

#include <cstring>
#include <vector>

#include "gltf_extras.h"

std::vector<JsonToken> jsonTokens(const char *json)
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
	std::vector<JsonToken> result;
	result.reserve(tokens.size());
	for (const jsmntok_t &t : tokens)
	{
		const JsonToken::Type type = t.type == JSMN_OBJECT	 ? JsonToken::Type::Object
									 : t.type == JSMN_ARRAY	 ? JsonToken::Type::Array
									 : t.type == JSMN_STRING ? JsonToken::Type::String
															 : JsonToken::Type::Primitive;
		result.push_back(
			{type, static_cast<std::size_t>(t.start), static_cast<std::size_t>(t.end), t.size});
	}
	return result;
}

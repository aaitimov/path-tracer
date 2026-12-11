#include "gltf_extras.h"
#include <cstdlib>
#include <cstring>
#include <regex>
#include <string>
#include <vector>

namespace
{
// The index of the token after token i and all the tokens inside it: tokens come in the order
// they start, so those are the ones that start before token i ends. A key is followed by its
// value, which ends after it. Without deep recursion, so that deeply nested JSON cannot overflow
// the stack.
std::size_t skipToken(const std::vector<JsonToken> &tokens, std::size_t i)
{
	if (tokens[i].type == JsonToken::Type::String && tokens[i].size == 1 && i + 1 < tokens.size())
	{
		return skipToken(tokens, i + 1); // a key: skip its value (never itself a key)
	}
	std::size_t next = i + 1;
	while (next < tokens.size() && tokens[next].start < tokens[i].end)
	{
		++next;
	}
	return next;
}

// The index of the value at `path` from the object at token 0, or tokens.size() if there is none.
std::size_t find(const char *json, const std::vector<JsonToken> &tokens,
				 const std::vector<std::string> &path)
{
	std::size_t at = 0;
	for (const std::string &key : path)
	{
		if (at >= tokens.size() || tokens[at].type != JsonToken::Type::Object)
		{
			return tokens.size();
		}
		const int members = tokens[at].size;
		std::size_t member = at + 1;
		at = tokens.size();
		for (int k = 0; k < members && member < tokens.size(); ++k)
		{
			const JsonToken &name = tokens[member];
			if (name.type == JsonToken::Type::String && name.end - name.start == key.size() &&
				std::strncmp(json + name.start, key.c_str(), key.size()) == 0)
			{
				at = member + 1;
				break;
			}
			member = skipToken(tokens, member);
		}
	}
	return at;
}

// JSON's number grammar: jsmn checks only a primitive's first character, and strtod would accept
// hexadecimal and other forms.
bool isJsonNumber(const std::string &text)
{
	static const std::regex number(R"(-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?)");
	return std::regex_match(text, number);
}
} // namespace

std::vector<double> extrasNumbers(const char *json, const std::vector<std::string> &path)
{
	const std::vector<JsonToken> tokens = jsonTokens(json);
	const std::size_t at = find(json, tokens, path);
	if (at >= tokens.size() || tokens[at].type != JsonToken::Type::Array)
	{
		return {};
	}
	std::vector<double> numbers;
	std::size_t element = at + 1;
	for (int k = 0; k < tokens[at].size && element < tokens.size(); ++k)
	{
		const JsonToken &token = tokens[element];
		const std::string text(json + token.start, token.end - token.start);
		if (token.type != JsonToken::Type::Primitive || !isJsonNumber(text))
		{
			return {};
		}
		numbers.push_back(std::strtod(text.c_str(), nullptr));
		element = skipToken(tokens, element);
	}
	return numbers;
}

std::optional<double> extrasNumber(const char *json, const std::vector<std::string> &path)
{
	const std::vector<JsonToken> tokens = jsonTokens(json);
	const std::size_t at = find(json, tokens, path);
	if (at >= tokens.size() || tokens[at].type != JsonToken::Type::Primitive)
	{
		return std::nullopt;
	}
	const std::string text(json + tokens[at].start, tokens[at].end - tokens[at].start);
	if (!isJsonNumber(text))
	{
		return std::nullopt;
	}
	return std::strtod(text.c_str(), nullptr);
}

std::optional<std::string> extrasString(const char *json, const std::vector<std::string> &path)
{
	const std::vector<JsonToken> tokens = jsonTokens(json);
	const std::size_t at = find(json, tokens, path);
	if (at >= tokens.size() || tokens[at].type != JsonToken::Type::String)
	{
		return std::nullopt;
	}
	std::string text(json + tokens[at].start, tokens[at].end - tokens[at].start);
	if (text.find('\\') != std::string::npos)
	{
		return std::nullopt;
	}
	return text;
}

bool extrasHas(const char *json, const std::vector<std::string> &path)
{
	const std::vector<JsonToken> tokens = jsonTokens(json);
	return find(json, tokens, path) < tokens.size();
}

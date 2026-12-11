#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/* The numbers of the array at `path` (keys of nested objects) in a JSON object, such as a glTF
 * object's `extras`: {"sky": {"horizon": [0.5, 0.7, 1]}} with the path {"sky", "horizon"} gives
 * 0.5, 0.7 and 1. Empty if `json` is null or not JSON, if there is no such array, or if one of its
 * elements is not a JSON number. */
std::vector<double> extrasNumbers(const char *json, const std::vector<std::string> &path);

/* The number at `path`; unset if there is none or the value is not a JSON number. */
std::optional<double> extrasNumber(const char *json, const std::vector<std::string> &path);

/* The string at `path`, as written between its quotes; unset if there is none, the value is not a
 * string, or it has an escape (a backslash), which this reader does not decode. */
std::optional<std::string> extrasString(const char *json, const std::vector<std::string> &path);

/* Whether there is any value at `path` in the JSON object `json`. */
bool extrasHas(const char *json, const std::vector<std::string> &path);

/* A token of JSON text, as jsmn (the parser inside cgltf) gives them, in the order they start:
 * `size` is the number of keys of an object, of elements of an array, and 1 for a key (its value
 * follows it). [start, end) is where it is in the text, without a string's quotes. */
struct JsonToken
{
	enum class Type : std::uint8_t
	{
		Object,
		Array,
		String,
		Primitive // a number, true, false or null
	};
	Type type;
	std::size_t start;
	std::size_t end;
	int size;
};

/* The tokens of `json`, or none if it is null or not JSON (src/cgltf.cpp). */
std::vector<JsonToken> jsonTokens(const char *json);

#pragma once
#include <string>
#include <vector>

/* The numbers of the array at `path` (keys of nested objects) in a JSON object, such as a glTF
 * object's `extras`: {"sky": {"horizon": [0.5, 0.7, 1]}} with the path {"sky", "horizon"} gives
 * 0.5, 0.7 and 1. Empty if `json` is null or not JSON, if there is no such array, or if one of its
 * elements is not a number. Read with the JSON parser inside cgltf (jsmn; src/cgltf.cpp). */
std::vector<double> extrasNumbers(const char *json, const std::vector<std::string> &path);

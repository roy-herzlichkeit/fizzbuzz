#pragma once

#include <string>

namespace fizzbuzz {

std::string trim(const std::string& value);
std::string toLowerAscii(std::string value);
bool containsInsensitive(const std::string& haystack, const std::string& needle);
std::string percentDecode(const std::string& value);
std::string jsonEscape(const std::string& value);

} // namespace fizzbuzz
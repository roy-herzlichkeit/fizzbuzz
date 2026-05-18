#pragma once

#include "fizzbuzz/models.hpp"

#include <functional>
#include <string>

namespace fizzbuzz {

class ResourceLinkRepository;

using Hasher = std::function<std::string(const std::string& url, int salt)>;

class UrlShortenerService {
public:
    explicit UrlShortenerService(ResourceLinkRepository& repository, Hasher hasher = {});

    ShortenResult shorten(const std::string& url);

private:
    ResourceLinkRepository& repository_;
    Hasher hasher_;
};

std::string hashString(const std::string& input, int salt = 0);

} // namespace fizzbuzz
#include "fizzbuzz/service.hpp"

#include "fizzbuzz/repository.hpp"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <stdexcept>

namespace fizzbuzz {

namespace {

constexpr std::uint64_t kBase = 131;
constexpr std::uint64_t kMod1 = 1000000007ULL;
constexpr std::uint64_t kMod2 = 1000000009ULL;

std::uint64_t modularMultiply(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t mod) {
    return (lhs * rhs) % mod;
}

std::uint64_t modularAdd(std::uint64_t lhs, std::uint64_t rhs, std::uint64_t mod) {
    const std::uint64_t sum = lhs + rhs;
    return sum >= mod ? sum - mod : sum;
}

std::string toBase36(std::uint64_t value) {
    if (value == 0) {
        return "0";
    }

    std::string result;
    while (value > 0) {
        const auto digit = static_cast<unsigned>(value % 36);
        result.push_back(digit < 10 ? static_cast<char>('0' + digit) : static_cast<char>('a' + digit - 10));
        value /= 36;
    }

    std::reverse(result.begin(), result.end());
    return result;
}

} // namespace

std::string hashString(const std::string& input, int salt) {
    std::uint64_t h1 = 0;
    std::uint64_t h2 = 0;
    std::uint64_t power1 = 1;
    std::uint64_t power2 = 1;

    const std::string salted = std::to_string(salt) + ':' + input;
    for (unsigned char ch : salted) {
        const std::uint64_t c = static_cast<std::uint64_t>(ch) + 1ULL;

        h1 = modularAdd(h1, modularMultiply(c, power1, kMod1), kMod1);
        h2 = modularAdd(h2, modularMultiply(c, power2, kMod2), kMod2);

        power1 = modularMultiply(power1, kBase, kMod1);
        power2 = modularMultiply(power2, kBase, kMod2);
    }

    return toBase36(h1) + toBase36(h2);
}

UrlShortenerService::UrlShortenerService(ResourceLinkRepository& repository, Hasher hasher)
    : repository_(repository)
    , hasher_(std::move(hasher)) {
    if (!hasher_) {
        hasher_ = [](const std::string& url, int salt) {
            return hashString(url, salt);
        };
    }
}

ShortenResult UrlShortenerService::shorten(const std::string& url) {
    if (url.empty()) {
        throw std::runtime_error("url is required");
    }

    if (const auto existing = repository_.findByUrl(url); existing.has_value()) {
        return ShortenResult{existing->idx, true};
    }

    for (int salt = 0; salt < 1000; ++salt) {
        const std::string id = hasher_(url, salt);
        if (const auto taken = repository_.findById(id); taken.has_value()) {
            if (taken->url == url) {
                return ShortenResult{id, true};
            }
            continue;
        }

        return ShortenResult{id, false};
    }

    throw std::runtime_error("Could not generate a collision-free id");
}

} // namespace fizzbuzz
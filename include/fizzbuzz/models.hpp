#pragma once

#include <string>
#include <utility>
#include <vector>

namespace fizzbuzz {

struct ResourceLink {
    std::string idx;
    std::string url;
};

struct ShortenResult {
    std::string id;
    bool reused {false};
};

struct HttpRequest {
    std::string method;
    std::string target;
    std::string version;
    std::string body;
    std::vector<std::pair<std::string, std::string>> headers;
};

struct HttpResponse {
    int status {200};
    std::string contentType {"application/json; charset=utf-8"};
    std::string body;
};

} // namespace fizzbuzz
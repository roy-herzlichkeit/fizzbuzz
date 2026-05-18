#pragma once

#include "fizzbuzz/models.hpp"

#include <functional>
#include <string>

namespace fizzbuzz {

class HttpServer {
public:
    using Handler = std::function<HttpResponse(const HttpRequest&)>;

    void serve(unsigned short port, Handler handler);
};

std::string serializeResponse(const HttpResponse& response);
std::string parseUrlFromBody(const std::string& contentType, const std::string& body);

} // namespace fizzbuzz
#include "fizzbuzz/application.hpp"
#include "fizzbuzz/http.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

using namespace fizzbuzz;

namespace {

std::string databaseUrlFromEnvironment() {
    if (const char* explicitUrl = std::getenv("DATABASE_URL"); explicitUrl != nullptr && *explicitUrl != '\0') {
        return std::string(explicitUrl);
    }

    return "postgres://postgres@localhost:5432/fizzbuzz";
}

unsigned short portFromEnvironment() {
    if (const char* explicitPort = std::getenv("PORT"); explicitPort != nullptr && *explicitPort != '\0') {
        return static_cast<unsigned short>(std::stoi(explicitPort));
    }

    return 3000;
}

} // namespace

int main() {
    try {
        UrlShortenerApplication app(databaseUrlFromEnvironment());
        HttpServer server;
        server.serve(portFromEnvironment(), [&app](const HttpRequest& request) {
            return app.handleRequest(request);
        });
    } catch (const std::exception& error) {
        std::cerr << error.what() << std::endl;
        return 1;
    }

    return 0;
}
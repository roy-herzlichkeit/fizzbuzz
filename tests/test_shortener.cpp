#include "fizzbuzz/application.hpp"
#include "fizzbuzz/repository.hpp"
#include "fizzbuzz/service.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace fizzbuzz;

namespace {

std::string databaseUrlFromEnvironment() {
    if (const char* explicitUrl = std::getenv("TEST_DATABASE_URL"); explicitUrl != nullptr && *explicitUrl != '\0') {
        return std::string(explicitUrl);
    }

    if (const char* explicitUrl = std::getenv("DATABASE_URL"); explicitUrl != nullptr && *explicitUrl != '\0') {
        return std::string(explicitUrl);
    }

    return "postgres://postgres@localhost:5432/fizzbuzz";
}

void expect(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testHashIsDeterministic() {
    expect(hashString("https://example.com", 0) == hashString("https://example.com", 0), "hash should be deterministic");
    expect(hashString("https://example.com", 0) != hashString("https://example.com", 1), "salt should affect the hash");
}

void testExistingUrlIsReused() {
    ResourceLinkRepository repository(databaseUrlFromEnvironment());
    repository.clear();
    UrlShortenerService service(repository);

    const auto first = service.shorten("https://example.com");
    expect(!first.reused, "first insert should not be reused");
    repository.insert(ResourceLink{first.id, "https://example.com"});

    const auto second = service.shorten("https://example.com");
    expect(second.reused, "existing URL should be reused");
    expect(second.id == first.id, "same URL should get the same id");
}

void testCollisionAdvancesSalt() {
    ResourceLinkRepository repository(databaseUrlFromEnvironment());
    repository.clear();
    repository.insert(ResourceLink{"taken-id", "https://taken.example"});

    int callCount = 0;
    UrlShortenerService service(repository, [&callCount](const std::string&, int salt) {
        ++callCount;
        if (salt == 0) {
            return std::string{"taken-id"};
        }
        return std::string{"free-id"};
    });

    const auto result = service.shorten("https://new.example");
    expect(result.id == "free-id", "collision handling should advance salt");
    expect(!result.reused, "new URL should not be marked reused");
    expect(callCount >= 2, "hasher should be retried after a collision");
}

void testApplicationPostAndGet() {
    const auto databaseUrl = databaseUrlFromEnvironment();
    UrlShortenerApplication app(databaseUrl);
    app.repository().clear();
    const auto expectedId = hashString("https://example.com", 0);

    HttpRequest postRequest;
    postRequest.method = "POST";
    postRequest.target = "/api";
    postRequest.headers = {{"Content-Type", "application/json"}};
    postRequest.body = "{\"url\":\"https://example.com\"}";

    const auto postResponse = app.handleRequest(postRequest);
    expect(postResponse.status == 201, "POST should return 201");
    expect(postResponse.body.find("Url converted succesfully") != std::string::npos, "POST response should match the JS payload");
    expect(postResponse.body.find(expectedId) != std::string::npos, "POST response should include the generated id");

    HttpRequest getRequest;
    getRequest.method = "GET";
    getRequest.target = "/api/" + expectedId;

    const auto getResponse = app.handleRequest(getRequest);
    expect(getResponse.status == 200, "GET should return 200");
    expect(getResponse.body.find("https://example.com") != std::string::npos, "GET should return the stored URL");
}

} // namespace

int main() {
    try {
        testHashIsDeterministic();
        testExistingUrlIsReused();
        testCollisionAdvancesSalt();
        testApplicationPostAndGet();
        std::cout << "All tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failure: " << error.what() << std::endl;
        return 1;
    }
}
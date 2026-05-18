#pragma once

#include "fizzbuzz/models.hpp"

#include <memory>
#include <string>

namespace fizzbuzz {

class ResourceLinkRepository;
class UrlShortenerService;

class UrlShortenerApplication {
public:
    explicit UrlShortenerApplication(std::string databaseUrl);
    ~UrlShortenerApplication();

    HttpResponse handleRequest(const HttpRequest& request);
    HttpResponse handleGet(const std::string& id);
    HttpResponse handlePost(const HttpRequest& request);

    ResourceLinkRepository& repository();
    UrlShortenerService& service();

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fizzbuzz
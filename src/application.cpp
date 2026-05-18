#include "fizzbuzz/application.hpp"

#include "fizzbuzz/http.hpp"
#include "fizzbuzz/repository.hpp"
#include "fizzbuzz/service.hpp"
#include "fizzbuzz/util.hpp"

#include <memory>
#include <stdexcept>

namespace fizzbuzz {

class UrlShortenerApplication::Impl {
public:
    explicit Impl(std::string databaseUrl)
        : repository(std::move(databaseUrl))
        , service(repository) {}

    ResourceLinkRepository repository;
    UrlShortenerService service;
};

UrlShortenerApplication::UrlShortenerApplication(std::string databaseUrl)
    : impl_(std::make_unique<Impl>(std::move(databaseUrl))) {}

UrlShortenerApplication::~UrlShortenerApplication() = default;

HttpResponse UrlShortenerApplication::handleRequest(const HttpRequest& request) {
    const auto path = request.target.substr(0, request.target.find('?'));
    if (request.method == "GET" && path.rfind("/api/", 0) == 0) {
        const auto id = path.substr(5);
        if (id.empty()) {
            return HttpResponse{404, "application/json; charset=utf-8", "{\"error\":\"Not found\"}"};
        }
        return handleGet(id);
    }

    if (request.method == "POST" && (path == "/api" || path == "/api/")) {
        return handlePost(request);
    }

    return HttpResponse{404, "application/json; charset=utf-8", "{\"error\":\"Not found\"}"};
}

HttpResponse UrlShortenerApplication::handleGet(const std::string& id) {
    const auto rows = impl_->repository.findAllById(id);

    std::string body = "[";
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i > 0) {
            body.push_back(',');
        }
        body += "{\"idx\":\"" + jsonEscape(rows[i].idx) + "\",\"url\":\"" + jsonEscape(rows[i].url) + "\"}";
    }
    body.push_back(']');

    return HttpResponse{200, "application/json; charset=utf-8", body};
}

HttpResponse UrlShortenerApplication::handlePost(const HttpRequest& request) {
    const auto contentType = [&request]() {
        for (const auto& [name, value] : request.headers) {
            if (toLowerAscii(name) == "content-type") {
                return value;
            }
        }
        return std::string{};
    }();

    const std::string url = parseUrlFromBody(contentType, request.body);
    const auto result = impl_->service.shorten(url);

    if (!result.reused) {
        impl_->repository.insert(ResourceLink{result.id, url});
    }

    const std::string body =
        "{\"message\":\"Url converted succesfully\",\"body\":{\"id\":{\"id\":\"" +
        jsonEscape(result.id) + "\"}}}";

    return HttpResponse{201, "application/json; charset=utf-8", body};
}

ResourceLinkRepository& UrlShortenerApplication::repository() {
    return impl_->repository;
}

UrlShortenerService& UrlShortenerApplication::service() {
    return impl_->service;
}

} // namespace fizzbuzz
#pragma once

#include "fizzbuzz/models.hpp"

#include <optional>
#include <string>
#include <vector>

namespace fizzbuzz {

class ResourceLinkRepository {
public:
    explicit ResourceLinkRepository(std::string databaseUrl);

    void clear();

    std::optional<ResourceLink> findByUrl(const std::string& url);
    std::optional<ResourceLink> findById(const std::string& id);
    std::vector<ResourceLink> findAllById(const std::string& id);
    void insert(const ResourceLink& link);

private:
    std::string databaseUrl_;
};

} // namespace fizzbuzz
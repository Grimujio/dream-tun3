#pragma once
#include "tt/core/content.hpp"
#include <string_view>

namespace tt {
std::string sha256(std::string_view bytes);

// A compiled bundle declares its resources and their byte identities. This
// checks consistency, not publisher authenticity or executable provenance.
class ResourceBundle {
public:
    explicit ResourceBundle(const fs::path& directory);
    explicit ResourceBundle(const Content& content);
    bool contains(const std::string& name) const;
    fs::path path(const std::string& name) const;
    std::string bytes(const std::string& name) const;
    Json json(const std::string& name) const;
    const std::string& identity() const;
private:
    friend struct Content;
    std::shared_ptr<const ResourceBundleData> data;
};
}

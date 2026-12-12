#pragma once
#include "tt/core/content.hpp"
#include <stdexcept>
#include <string_view>

namespace tt {
struct Scene;
struct SceneBody;
std::string sha256(std::string_view bytes);

class ResourceError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct ResourceBundleStats {
    std::uint64_t fileReads=0;
    std::uint64_t checksums=0;
    std::uint64_t jsonDecodes=0;
    std::uint64_t bytesRead = 0;
    std::uint64_t sceneBodyDecodes = 0;
};

// A compiled bundle declares its resources and their byte identities. This
// checks consistency, not publisher authenticity or executable provenance.
class ResourceBundle {
public:
    explicit ResourceBundle(const fs::path& directory);
    explicit ResourceBundle(const Content& content);
    bool contains(const std::string& name) const;
    const std::string& bytes(const std::string& name) const;
    const Json& json(const std::string& name) const;
    std::shared_ptr<const std::string> byteData(const std::string& name) const;
    std::shared_ptr<const Json> jsonDocument(const std::string& name) const;
    const std::string& identity() const;
    ResourceBundleStats statistics() const;
private:
    friend struct Content;
    friend struct Scene;
    using SceneBodyDecoder = std::shared_ptr<const SceneBody> (*)(const ResourceBundle&, const std::string&);
    std::shared_ptr<const SceneBody> sceneBody(const std::string& name, SceneBodyDecoder decode) const;
    std::shared_ptr<const ResourceBundleData> data;
};
}

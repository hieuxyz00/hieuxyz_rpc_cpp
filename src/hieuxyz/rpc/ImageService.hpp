#pragma once
#include <string>
#include <optional>
#include <vector>
#include <curl/curl.h>
#include <nlohmann/json.hpp>

namespace hieuxyz::rpc {

struct DiscordAsset {
    std::string id;
    int type;
    std::string name;
};

struct UploadResult {
    std::string id;
    std::optional<std::string> message_id;
};

/**
 * @class ImageService
 * @brief Handles image uploads, external proxying, and asset renewal via HTTP.
 */
class ImageService {
public:
    explicit ImageService(std::optional<std::string> apiBaseUrl = std::nullopt);
    ~ImageService();
    std::optional<UploadResult> getExternalUrl(const std::string& url);
    std::optional<UploadResult> uploadImage(const std::string& filePath, const std::string& fileName);
    std::optional<std::string> renewImage(const std::string& assetId);
    std::vector<DiscordAsset> fetchApplicationAssets(const std::string& applicationId);

private:
    std::string apiBaseUrl;
    static size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp);
};

}
#pragma once
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace hieuxyz::rpc {

inline constexpr const char* DEFAULT_IMAGE_SERVICE_URL = "https://rpc-api.hieuxyz.workers.dev";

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
    explicit ImageService(std::optional<std::string> apiBaseUrl = std::nullopt,
                          std::string discordApiBaseUrl = "https://discord.com/api/v10");
    ~ImageService();
    std::optional<UploadResult> getExternalUrl(const std::string& url);
    std::optional<UploadResult> uploadImage(const std::string& filePath,
                                            const std::string& fileName);
    std::optional<std::string> renewImage(const std::string& assetId);
    std::vector<DiscordAsset> fetchApplicationAssets(const std::string& applicationId);

  private:
    std::string apiBaseUrl;
    std::string discordApiBaseUrl;
    static size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp);
};

} // namespace hieuxyz::rpc

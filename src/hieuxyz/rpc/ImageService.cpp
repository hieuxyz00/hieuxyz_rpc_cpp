#include "ImageService.hpp"
#include "../utils/logger.hpp"
#include <filesystem>

namespace hieuxyz::rpc {

namespace {
struct CurlRuntime {
    CurlRuntime() {
        curl_global_init(CURL_GLOBAL_ALL);
    }
    ~CurlRuntime() {
        curl_global_cleanup();
    }
};
void configure(CURL* curl) {
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
}
} // namespace

ImageService::ImageService(std::optional<std::string> apiBaseUrl, std::string discordApiBaseUrl)
    : apiBaseUrl(std::move(apiBaseUrl).value_or(DEFAULT_IMAGE_SERVICE_URL)),
      discordApiBaseUrl(std::move(discordApiBaseUrl)) {
    static CurlRuntime runtime;
}

ImageService::~ImageService() {}

size_t ImageService::WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    ((std::string*)userp)->append((char*)contents, size * nmemb);
    return size * nmemb;
}

std::optional<UploadResult> ImageService::getExternalUrl(const std::string& url) {
    CURL* curl = curl_easy_init();
    if (!curl)
        return std::nullopt;
    configure(curl);

    std::string readBuffer;
    char* escaped = curl_easy_escape(curl, url.c_str(), static_cast<int>(url.length()));
    if (!escaped) {
        curl_easy_cleanup(curl);
        return std::nullopt;
    }
    std::string targetUrl = apiBaseUrl + "/image?url=" + escaped;
    curl_free(escaped);

    curl_easy_setopt(curl, CURLOPT_URL, targetUrl.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    if (res == CURLE_OK) {
        try {
            auto j = nlohmann::json::parse(readBuffer);
            if (j.contains("status") && j["status"] == 200 && j.contains("id")) {
                UploadResult r;
                r.id = j["id"].get<std::string>();
                return r;
            }
        } catch (const nlohmann::json::exception& error) {
            utils::logger::warn("Invalid image response: " + std::string(error.what()));
        }
    } else {
        utils::logger::error("CURL getExternalUrl failed: " + std::string(curl_easy_strerror(res)));
    }
    return std::nullopt;
}

std::optional<UploadResult> ImageService::uploadImage(const std::string& filePath,
                                                      const std::string& fileName) {
    if (!std::filesystem::exists(filePath)) {
        utils::logger::error("File not found: " + filePath);
        return std::nullopt;
    }

    CURL* curl = curl_easy_init();
    if (!curl)
        return std::nullopt;
    configure(curl);

    std::string readBuffer;
    std::string targetUrl = apiBaseUrl + "/upload";

    curl_mime* form = curl_mime_init(curl);
    curl_mimepart* field = nullptr;

    field = curl_mime_addpart(form);
    curl_mime_name(field, "file");
    curl_mime_filedata(field, filePath.c_str());
    curl_mime_filename(field, fileName.c_str());

    field = curl_mime_addpart(form);
    curl_mime_name(field, "file_name");
    curl_mime_data(field, fileName.c_str(), CURL_ZERO_TERMINATED);

    curl_easy_setopt(curl, CURLOPT_URL, targetUrl.c_str());
    curl_easy_setopt(curl, CURLOPT_MIMEPOST, form);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);

    CURLcode res = curl_easy_perform(curl);
    curl_mime_free(form);
    curl_easy_cleanup(curl);

    if (res == CURLE_OK) {
        try {
            auto j = nlohmann::json::parse(readBuffer);
            if (j.contains("status") && j["status"] == 200 && j.contains("id")) {
                UploadResult r;
                r.id = j["id"].get<std::string>();
                if (j.contains("message_id") && !j["message_id"].is_null()) {
                    r.message_id = j["message_id"].get<std::string>();
                }
                return r;
            }
        } catch (std::exception& e) {
            utils::logger::error("JSON parse error in uploadImage: " + std::string(e.what()));
        }
    } else {
        utils::logger::error("CURL uploadImage failed: " + std::string(curl_easy_strerror(res)));
    }
    return std::nullopt;
}

std::optional<std::string> ImageService::renewImage(const std::string& assetId) {
    CURL* curl = curl_easy_init();
    if (!curl)
        return std::nullopt;
    configure(curl);

    std::string readBuffer;
    std::string targetUrl = apiBaseUrl + "/renew";
    nlohmann::json body = {{"asset_id", assetId}};
    std::string jsonStr = body.dump();

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, targetUrl.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonStr.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res == CURLE_OK) {
        try {
            auto j = nlohmann::json::parse(readBuffer);
            if (j.contains("status") && j["status"] == 200 && j.contains("id")) {
                utils::logger::info("Successfully renewed asset: " + assetId);
                return j["id"].get<std::string>();
            }
        } catch (const nlohmann::json::exception& error) {
            utils::logger::warn("Invalid renewal response: " + std::string(error.what()));
        }
    }
    return std::nullopt;
}

std::vector<DiscordAsset> ImageService::fetchApplicationAssets(const std::string& applicationId) {
    CURL* curl = curl_easy_init();
    if (!curl)
        return {};
    configure(curl);

    std::string readBuffer;
    std::string targetUrl = discordApiBaseUrl + "/oauth2/applications/" + applicationId + "/assets";

    curl_easy_setopt(curl, CURLOPT_URL, targetUrl.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);

    CURLcode res = curl_easy_perform(curl);
    curl_easy_cleanup(curl);

    std::vector<DiscordAsset> assets;
    if (res == CURLE_OK) {
        try {
            auto j = nlohmann::json::parse(readBuffer);
            if (j.is_array()) {
                for (const auto& item : j) {
                    assets.push_back(
                        {item.value("id", ""), item.value("type", 0), item.value("name", "")});
                }
            }
        } catch (std::exception& e) {
            utils::logger::error("Failed to fetch assets: " + std::string(e.what()));
        }
    }
    return assets;
}

} // namespace hieuxyz::rpc

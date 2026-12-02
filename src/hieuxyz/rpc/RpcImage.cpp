#include "RpcImage.hpp"
#include <filesystem>
#include <regex>

namespace hieuxyz::rpc {

std::shared_ptr<RpcImage> RpcImage::from_string(const std::string& source) {
    if (source.find("https://") == 0 || source.find("http://") == 0) {
        static const std::regex discordUrl(
            R"(^https?://(?:cdn\.discordapp\.com|media\.discordapp\.net)(?::[0-9]+)?/([^#]*)(?:#.*)?$)",
            std::regex::icase);
        std::smatch match;
        if (std::regex_match(source, match, discordUrl)) {
            return std::make_shared<DiscordImage>(match[1].str());
        }
        return std::make_shared<ExternalImage>(source);
    }
    if (source.find("attachments/") == 0 || source.find("external/") == 0) {
        return std::make_shared<DiscordImage>(source);
    }

    static const std::regex alphaNumRegex("^[a-zA-Z0-9_]+$");
    static const std::regex snowFlakeRegex("^\\d{17,20}$");

    if (std::regex_match(source, alphaNumRegex) && !std::regex_match(source, snowFlakeRegex)) {
        return std::make_shared<ApplicationImage>(source);
    }

    return std::make_shared<RawImage>(source);
}

std::optional<UploadResult> DiscordImage::resolve(ImageService&) {
    UploadResult r;
    if (key.find("mp:") == 0)
        r.id = key;
    else
        r.id = "mp:" + key;
    return r;
}
std::string DiscordImage::getCacheKey() {
    return "discord:" + key;
}

std::optional<UploadResult> ExternalImage::resolve(ImageService& service) {
    return service.getExternalUrl(url);
}
std::string ExternalImage::getCacheKey() {
    return "external:" + url;
}

LocalImage::LocalImage(std::string p, std::optional<std::string> n) : path(std::move(p)) {
    if (n)
        name = *n;
    else
        name = std::filesystem::path(path).filename().string();
}
std::optional<UploadResult> LocalImage::resolve(ImageService& service) {
    return service.uploadImage(path, name);
}
std::string LocalImage::getCacheKey() {
    return "local:" + path + ":" + name;
}

std::optional<UploadResult> RawImage::resolve(ImageService&) {
    UploadResult r;
    r.id = key;
    return r;
}
std::string RawImage::getCacheKey() {
    return "raw:" + key;
}

std::optional<UploadResult> ApplicationImage::resolve(ImageService&) {
    UploadResult r;
    r.id = "app_asset:" + name;
    return r;
}
std::string ApplicationImage::getCacheKey() {
    return "app_asset:" + name;
}

} // namespace hieuxyz::rpc

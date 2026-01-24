#include "RpcImage.hpp"
#include <filesystem>
#include <regex>

namespace hieuxyz::rpc {

std::shared_ptr<RpcImage> RpcImage::from_string(const std::string& source) {
    if (source.find("https://") == 0 || source.find("http://") == 0) {
        if (source.find("cdn.discordapp.com") != std::string::npos || 
            source.find("media.discordapp.net") != std::string::npos) {
             return std::make_shared<DiscordImage>(source); 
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

std::optional<std::string> DiscordImage::resolve(ImageService&) {
    if (key.find("mp:") == 0) return key;
    return "mp:" + key;
}
std::string DiscordImage::getCacheKey() { return "discord:" + key; }

std::optional<std::string> ExternalImage::resolve(ImageService& service) {
    return service.getExternalUrl(url);
}
std::string ExternalImage::getCacheKey() { return "external:" + url; }

LocalImage::LocalImage(std::string p, std::optional<std::string> n) : path(std::move(p)) {
    if(n) name = *n;
    else name = std::filesystem::path(path).filename().string();
}
std::optional<std::string> LocalImage::resolve(ImageService& service) {
    return service.uploadImage(path, name);
}
std::string LocalImage::getCacheKey() { return "local:" + path; }

std::optional<std::string> RawImage::resolve(ImageService&) { return key; }
std::string RawImage::getCacheKey() { return "raw:" + key; }

std::optional<std::string> ApplicationImage::resolve(ImageService&) {
    return "app_asset:" + name;
}
std::string ApplicationImage::getCacheKey() { return "app_asset:" + name; }

}
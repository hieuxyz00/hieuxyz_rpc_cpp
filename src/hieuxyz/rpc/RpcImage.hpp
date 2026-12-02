#pragma once
#include "ImageService.hpp"
#include <memory>
#include <optional>
#include <string>

namespace hieuxyz::rpc {

/**
 * @class RpcImage
 * @brief Base abstract class for all RPC image types.
 */
class RpcImage {
  public:
    virtual ~RpcImage() = default;
    virtual std::optional<UploadResult> resolve(ImageService& service) = 0;
    virtual std::string getCacheKey() = 0;

    static std::shared_ptr<RpcImage> from_string(const std::string& source);
};

class DiscordImage : public RpcImage {
    std::string key;

  public:
    explicit DiscordImage(std::string k) : key(std::move(k)) {}
    std::optional<UploadResult> resolve(ImageService&) override;
    std::string getCacheKey() override;
};

class ExternalImage : public RpcImage {
    std::string url;

  public:
    explicit ExternalImage(std::string u) : url(std::move(u)) {}
    std::optional<UploadResult> resolve(ImageService& service) override;
    std::string getCacheKey() override;
};

class LocalImage : public RpcImage {
    std::string path;
    std::string name;

  public:
    LocalImage(std::string p, std::optional<std::string> n = std::nullopt);
    std::optional<UploadResult> resolve(ImageService& service) override;
    std::string getCacheKey() override;
};

class RawImage : public RpcImage {
    std::string key;

  public:
    explicit RawImage(std::string k) : key(std::move(k)) {}
    std::optional<UploadResult> resolve(ImageService&) override;
    std::string getCacheKey() override;
};

class ApplicationImage : public RpcImage {
    std::string name;

  public:
    explicit ApplicationImage(std::string n) : name(std::move(n)) {}
    std::optional<UploadResult> resolve(ImageService&) override;
    std::string getCacheKey() override;
};

} // namespace hieuxyz::rpc
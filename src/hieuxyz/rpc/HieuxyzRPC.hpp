#pragma once
#include <memory>
#include <functional>
#include <thread>
#include <mutex>
#include <map>
#include <atomic>
#include <condition_variable>
#include "ImageService.hpp"
#include "RpcImage.hpp"
#include "../gateway/entities/types.hpp"

namespace hieuxyz::rpc {

using UpdateCallback = std::function<void()>;
using namespace hieuxyz::gateway::entities;

enum class DiscordPlatform {
    Desktop, Android, Ios, Samsung, Xbox, Ps4, Ps5, Embedded
};

/**
 * @class HieuxyzRPC
 * @brief Builder class for constructing Discord Rich Presence activities.
 * Supports chainable methods and handles asset resolution.
 */
class HieuxyzRPC {
public:
    HieuxyzRPC(ImageService& imageService, UpdateCallback onUpdate);
    ~HieuxyzRPC();

    // Getters
    std::string get_currentStatus() const;

    // Setters
    HieuxyzRPC& setName(const std::string& name);
    HieuxyzRPC& setDetails(const std::string& details);
    HieuxyzRPC& setState(const std::string& state);
    HieuxyzRPC& setType(int type);
    HieuxyzRPC& setTimestamps(std::optional<uint64_t> start, std::optional<uint64_t> end);
    HieuxyzRPC& setParty(uint32_t current, uint32_t max, const std::string& id = "hieuxyz");
    HieuxyzRPC& setLargeImage(std::shared_ptr<RpcImage> img, std::optional<std::string> text = std::nullopt);
    HieuxyzRPC& setLargeImage(const std::string& source, std::optional<std::string> text = std::nullopt);
    HieuxyzRPC& setSmallImage(std::shared_ptr<RpcImage> img, std::optional<std::string> text = std::nullopt);
    HieuxyzRPC& setSmallImage(const std::string& source, std::optional<std::string> text = std::nullopt);
    HieuxyzRPC& setButtons(const std::vector<std::pair<std::string, std::string>>& buttons);
    HieuxyzRPC& addButton(const std::string& label, const std::string& url);
    HieuxyzRPC& setApplicationId(const std::string& id);
    HieuxyzRPC& setStatus(const std::string& status);
    HieuxyzRPC& setPlatform(const std::string& platform);
    void build(); 
    void updateRPC(); 
    void clear();
    void destroy();
    std::optional<Activity> buildActivity();

private:
    ImageService& imageService;
    UpdateCallback onUpdate;
    Activity activity;
    std::string status = "online";
    std::string applicationId = "1416676323459469363";

    struct PendingAssets {
        std::shared_ptr<RpcImage> large_image;
        std::optional<std::string> large_text;
        std::shared_ptr<RpcImage> small_image;
        std::optional<std::string> small_text;
    } pendingAssets;

    std::map<std::string, std::string> resolvedAssetsCache;
    std::map<std::string, std::map<std::string, std::string>> applicationAssetsCache;
    std::mutex cacheMutex;
    const size_t MAX_CACHE_SIZE = 50;
    std::jthread renewalThread;
    std::condition_variable renewalCv;
    std::mutex renewalMutex;
    std::string sanitize(const std::string& str, size_t len = 128);
    void startBackgroundRenewal();
    std::optional<uint64_t> getExpiryTime(const std::string& assetKey);
    std::string renewAssetIfNeeded(const std::string& cacheKey, const std::string& assetKey);
    void ensureAppAssetsLoaded();
    std::optional<std::string> resolveImage(std::shared_ptr<RpcImage> img);
};

}
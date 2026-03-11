#include "HieuxyzRPC.hpp"
#include "../utils/logger.hpp"
#include <future>
#include <chrono>

namespace hieuxyz::rpc {

HieuxyzRPC::HieuxyzRPC(ImageService& svc, UpdateCallback cb) 
    : imageService(svc), onUpdate(cb) {
    activity.type = 0;
    startBackgroundRenewal();
}

HieuxyzRPC::~HieuxyzRPC() {
    destroy();
}

void HieuxyzRPC::destroy() {
    renewalThread.request_stop(); 
    {
        std::lock_guard<std::mutex> lock(renewalMutex);
        renewalCv.notify_all();
    }
}

std::string HieuxyzRPC::sanitize(const std::string& str, size_t len) {
    return str.length() > len ? str.substr(0, len) : str;
}

std::string HieuxyzRPC::get_currentStatus() const { return status; }

HieuxyzRPC& HieuxyzRPC::setName(const std::string& name) { 
    activity.name = sanitize(name); 
    return *this; 
}

HieuxyzRPC& HieuxyzRPC::setDetails(const std::string& details) { 
    activity.details = sanitize(details); 
    return *this; 
}

HieuxyzRPC& HieuxyzRPC::setState(const std::string& state) { 
    activity.state = sanitize(state); 
    return *this; 
}

HieuxyzRPC& HieuxyzRPC::setType(int type) { 
    activity.type = type; 
    return *this; 
}

HieuxyzRPC& HieuxyzRPC::setTimestamps(std::optional<uint64_t> start, std::optional<uint64_t> end) {
    activity.timestamps = ActivityTimestamps{start, end};
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setParty(uint32_t current, uint32_t max, const std::string& id) {
    activity.party = ActivityParty{id, std::vector<uint32_t>{current, max}};
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setLargeImage(std::shared_ptr<RpcImage> img, std::optional<std::string> text) {
    pendingAssets.large_image = img;
    pendingAssets.large_text = text ? std::optional<std::string>(sanitize(*text)) : std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setLargeImage(const std::string& source, std::optional<std::string> text) {
    return setLargeImage(RpcImage::from_string(source), text);
}

HieuxyzRPC& HieuxyzRPC::setSmallImage(std::shared_ptr<RpcImage> img, std::optional<std::string> text) {
    pendingAssets.small_image = img;
    pendingAssets.small_text = text ? std::optional<std::string>(sanitize(*text)) : std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setSmallImage(const std::string& source, std::optional<std::string> text) {
    return setSmallImage(RpcImage::from_string(source), text);
}

HieuxyzRPC& HieuxyzRPC::setButtons(const std::vector<std::pair<std::string, std::string>>& buttons) {
    std::vector<std::string> labels;
    std::vector<std::string> urls;
    int count = 0;
    for(const auto& b : buttons) {
        if(count++ >= 2) break;
        labels.push_back(sanitize(b.first, 32));
        urls.push_back(b.second);
    }
    activity.buttons = labels;
    activity.metadata = ActivityMetadata{urls};
    return *this;
}

HieuxyzRPC& HieuxyzRPC::addButton(const std::string& label, const std::string& url) {
    if(!activity.buttons) activity.buttons = std::vector<std::string>();
    if(!activity.metadata) activity.metadata = ActivityMetadata{};
    
    if(activity.buttons->size() >= 2) {
        utils::logger::warn("Cannot add more than 2 buttons.");
        return *this;
    }
    activity.buttons->push_back(sanitize(label, 32));
    activity.metadata->button_urls.push_back(url);
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setApplicationId(const std::string& id) { 
    applicationId = id; 
    return *this; 
}

HieuxyzRPC& HieuxyzRPC::setStatus(const std::string& st) { 
    status = st; 
    return *this; 
}

HieuxyzRPC& HieuxyzRPC::setPlatform(const std::string& pf) { 
    activity.platform = pf; 
    return *this; 
}

HieuxyzRPC& HieuxyzRPC::setFlags(uint32_t flags) {
    activity.flags = flags;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setSyncId(const std::string& syncId) {
    activity.sync_id = syncId;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setSecrets(std::optional<std::string> join, std::optional<std::string> spectate, std::optional<std::string> match) {
    activity.secrets = ActivitySecrets{join, spectate, match};
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setInstance(bool instance) {
    activity.instance = instance;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearDetails() {
    activity.details = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearState() {
    activity.state = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearTimestamps() {
    activity.timestamps = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearParty() {
    activity.party = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearButtons() {
    activity.buttons = std::nullopt;
    activity.metadata = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearSecrets() {
    activity.secrets = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearInstance() {
    activity.instance = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearLargeImage() {
    pendingAssets.large_image = nullptr;
    pendingAssets.large_text = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearSmallImage() {
    pendingAssets.small_image = nullptr;
    pendingAssets.small_text = std::nullopt;
    return *this;
}

void HieuxyzRPC::build() { onUpdate(); }
void HieuxyzRPC::updateRPC() { build(); }

void HieuxyzRPC::clear() {
    activity = Activity{};
    pendingAssets = PendingAssets{};
    applicationId = "1416676323459469363";
    status = "online";
    utils::logger::info("RPC cleared.");
    onUpdate();
}

void HieuxyzRPC::clearCache() {
    std::lock_guard<std::mutex> lock(cacheMutex);
    resolvedAssetsCache.clear();
    applicationAssetsCache.clear();
    assetMessageIds.clear();
    utils::logger::info("RPC Asset cache has been cleared.");
}

std::optional<uint64_t> HieuxyzRPC::getExpiryTime(const std::string& assetKey) {
    if(assetKey.find("mp:attachments") != 0) return std::nullopt;
    size_t exPos = assetKey.find("ex=");
    if(exPos != std::string::npos) {
        size_t end = assetKey.find("&", exPos);
        std::string hex = assetKey.substr(exPos + 3, end - (exPos + 3));
        try {
            return std::stoull(hex, nullptr, 16) * 1000;
        } catch(...) {}
    }
    return std::nullopt;
}

std::string HieuxyzRPC::renewAssetIfNeeded(const std::string& cacheKey, const std::string& assetKey) {
    auto expiry = getExpiryTime(assetKey);
    auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    
    if (expiry && *expiry < now + 3600000) {
        std::string messageId;
        {
            std::lock_guard<std::mutex> lock(cacheMutex);
            if(assetMessageIds.count(cacheKey)) messageId = assetMessageIds[cacheKey];
        }

        if(!messageId.empty()) {
            size_t pos = assetKey.find("mp:attachments/");
            if (pos != std::string::npos) {
                // assetKey = mp:attachments/CHANNEL/ATT_ID/FILENAME
                std::string path = assetKey.substr(pos + 15);
                size_t firstSlash = path.find('/');
                if(firstSlash != std::string::npos) {
                    std::string channelId = path.substr(0, firstSlash);
                    size_t lastSlash = path.rfind('/');
                    std::string filename = path.substr(lastSlash + 1);
                    size_t qPos = filename.find('?');
                    if(qPos != std::string::npos) filename = filename.substr(0, qPos);

                    std::string renewId = channelId + "/" + messageId + "/" + filename;
                    auto newId = imageService.renewImage(renewId);
                    if (newId) {
                        std::lock_guard<std::mutex> lock(cacheMutex);
                        resolvedAssetsCache[cacheKey] = *newId;
                        return *newId;
                    }
                }
            }
        } else {
            utils::logger::warn("Cannot renew asset: Message ID missing for " + cacheKey);
        }
        utils::logger::warn("Failed to renew asset, will use old one.");
    }
    return assetKey;
}

void HieuxyzRPC::startBackgroundRenewal() {
    renewalThread = std::jthread([this](std::stop_token stop) {
        while (!stop.stop_requested()) {
            std::unique_lock<std::mutex> lock(renewalMutex);
            renewalCv.wait_for(lock, std::chrono::minutes(10), [&stop]{ return stop.stop_requested(); });
            if (stop.stop_requested()) break;
            std::map<std::string, std::string> snapshot;
            {
                std::lock_guard<std::mutex> cLock(cacheMutex);
                snapshot = resolvedAssetsCache;
            }
            
            for(const auto& [k, v] : snapshot) {
                if (stop.stop_requested()) break;
                renewAssetIfNeeded(k, v);
            }
        }
    });
}

void HieuxyzRPC::ensureAppAssetsLoaded() {
    std::lock_guard<std::mutex> lock(cacheMutex);
    if(applicationAssetsCache.find(applicationId) == applicationAssetsCache.end()) {
        utils::logger::info("Fetching assets for App ID: " + applicationId);
        auto assets = imageService.fetchApplicationAssets(applicationId);
        std::map<std::string, std::string> map;
        for(const auto& a : assets) map[a.name] = a.id;
        applicationAssetsCache[applicationId] = map;
        utils::logger::info("Loaded " + std::to_string(assets.size()) + " assets.");
    }
}

std::optional<std::string> HieuxyzRPC::resolveImage(std::shared_ptr<RpcImage> img) {
    if(!img) return std::nullopt;
    std::string cacheKey = img->getCacheKey();
    
    if(cacheKey.find("app_asset:") == 0) {
        ensureAppAssetsLoaded();
        std::string name = cacheKey.substr(10);
        std::lock_guard<std::mutex> lock(cacheMutex);
        if(applicationAssetsCache[applicationId].count(name)) {
            return applicationAssetsCache[applicationId][name];
        }
        utils::logger::warn("Asset with name \"" + name + "\" not found for Application ID " + applicationId);
        return std::nullopt;
    }

    {
        std::unique_lock<std::mutex> lock(cacheMutex);
        if(resolvedAssetsCache.count(cacheKey)) {
            std::string val = resolvedAssetsCache[cacheKey];
            lock.unlock();
            return renewAssetIfNeeded(cacheKey, val);
        }
    }

    auto resolved = img->resolve(imageService);
    if(resolved) {
        if(resolved->message_id) {
            std::lock_guard<std::mutex> lock(cacheMutex);
            assetMessageIds[cacheKey] = *resolved->message_id;
        }

        std::string assetId = resolved->id;
        if(assetId.find("app_asset:") == 0) {
            return resolveImage(std::make_shared<ApplicationImage>(assetId.substr(10)));
        }
        std::lock_guard<std::mutex> lock(cacheMutex);
        if(resolvedAssetsCache.size() >= MAX_CACHE_SIZE) resolvedAssetsCache.erase(resolvedAssetsCache.begin());
        resolvedAssetsCache[cacheKey] = assetId;
        return assetId;
    }
    return std::nullopt;
}

std::optional<Activity> HieuxyzRPC::buildActivity() {
    Activity finalActivity = activity;
    
    auto large = resolveImage(pendingAssets.large_image);
    auto small = resolveImage(pendingAssets.small_image);

    if(large || small) {
        ActivityAssets assets;
        assets.large_image = large;
        assets.large_text = pendingAssets.large_text;
        assets.small_image = small;
        assets.small_text = pendingAssets.small_text;
        finalActivity.assets = assets;
    }

    finalActivity.application_id = applicationId;
    if(finalActivity.name.empty()) finalActivity.name = "hieuxyzRPC";
    if(finalActivity.details || finalActivity.state || finalActivity.assets || finalActivity.party || finalActivity.timestamps) {
        return finalActivity;
    }
    if(finalActivity.name != "hieuxyzRPC") return finalActivity;
    return std::nullopt;
}

}
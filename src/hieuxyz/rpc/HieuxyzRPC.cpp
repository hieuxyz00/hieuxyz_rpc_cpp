#include "HieuxyzRPC.hpp"
#include "../utils/logger.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <future>

namespace hieuxyz::rpc {

HieuxyzRPC::HieuxyzRPC(ImageService& svc, UpdateCallback cb)
    : imageService(svc), onUpdate(std::move(cb)) {
    activity.type = 0;
    activity.platform = "desktop";
}

HieuxyzRPC::~HieuxyzRPC() {
    destroy();
}

void HieuxyzRPC::destroy() {
    stopBackgroundRenewal();
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    clearCache();
    activity = Activity{};
    pendingAssets = PendingAssets{};
    activityFields.clear();
}

void HieuxyzRPC::stopBackgroundRenewal() {
    renewalThread.request_stop();
    {
        std::lock_guard<std::mutex> lock(renewalMutex);
        renewalCv.notify_all();
    }
    if (renewalThread.joinable() && renewalThread.get_id() != std::this_thread::get_id())
        renewalThread.join();
}

std::string HieuxyzRPC::sanitize(const std::string& str, size_t len) {
    size_t end = 0, count = 0;
    while (end < str.size() && count < len) {
        auto byte = static_cast<unsigned char>(str[end]);
        size_t width = byte < 0x80 ? 1 : byte < 0xE0 ? 2 : byte < 0xF0 ? 3 : 4;
        end = std::min(str.size(), end + width);
        ++count;
    }
    return str.substr(0, end);
}

std::string HieuxyzRPC::get_currentStatus() const {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return status;
}

HieuxyzRPC& HieuxyzRPC::setName(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("name");
    activity.name = sanitize(name);
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setDetails(const std::string& details) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("details");
    activity.details = sanitize(details);
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setState(const std::string& state) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("state");
    activity.state = sanitize(state);
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setType(int type) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("type");
    activity.type = type;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setTimestamps(std::optional<uint64_t> start, std::optional<uint64_t> end) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("timestamps");
    activity.timestamps = ActivityTimestamps{start, end};
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setParty(uint32_t current, uint32_t max, const std::string& id) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("party");
    activity.party = ActivityParty{id, std::vector<uint32_t>{current, max}};
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setLargeImage(std::shared_ptr<RpcImage> img,
                                      std::optional<std::string> text) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    pendingAssets.large_image = std::move(img);
    pendingAssets.large_text = text ? std::optional<std::string>(sanitize(*text)) : std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setLargeImage(const std::string& source, std::optional<std::string> text) {
    return setLargeImage(RpcImage::from_string(source), std::move(text));
}

HieuxyzRPC& HieuxyzRPC::setSmallImage(std::shared_ptr<RpcImage> img,
                                      std::optional<std::string> text) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    pendingAssets.small_image = std::move(img);
    pendingAssets.small_text = text ? std::optional<std::string>(sanitize(*text)) : std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setSmallImage(const std::string& source, std::optional<std::string> text) {
    return setSmallImage(RpcImage::from_string(source), std::move(text));
}

HieuxyzRPC&
HieuxyzRPC::setButtons(const std::vector<std::pair<std::string, std::string>>& buttons) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("buttons");
    std::vector<std::string> labels;
    std::vector<std::string> urls;
    int count = 0;
    for (const auto& b : buttons) {
        if (count++ >= 2)
            break;
        labels.push_back(sanitize(b.first, 32));
        urls.push_back(b.second);
    }
    activity.buttons = labels;
    activity.metadata = ActivityMetadata{urls};
    return *this;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): public label/URL builder API.
HieuxyzRPC& HieuxyzRPC::addButton(const std::string& label, const std::string& url) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("buttons");
    if (!activity.buttons)
        activity.buttons = std::vector<std::string>();
    if (!activity.metadata)
        activity.metadata = ActivityMetadata{};

    if (activity.buttons->size() >= 2) {
        utils::logger::warn("Cannot add more than 2 buttons.");
        return *this;
    }
    activity.buttons->push_back(sanitize(label, 32));
    activity.metadata->button_urls.push_back(url);
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setApplicationId(const std::string& id) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    if (id.size() < 17 || id.size() > 20 ||
        !std::all_of(id.begin(), id.end(), [](unsigned char c) { return c >= '0' && c <= '9'; }))
        throw std::invalid_argument("The app ID must be a valid number string (17-20 digits).");
    applicationId = id;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setStatus(const std::string& st) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    status = st;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setPlatform(const std::string& pf) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activity.platform = pf;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setFlags(uint32_t flags) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("flags");
    activity.flags = flags;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setSyncId(const std::string& syncId) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("sync_id");
    activity.sync_id = syncId;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setSecrets(std::optional<std::string> join,
                                   std::optional<std::string> spectate,
                                   std::optional<std::string> match) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("secrets");
    activity.secrets = ActivitySecrets{std::move(join), std::move(spectate), std::move(match)};
    return *this;
}

HieuxyzRPC& HieuxyzRPC::setInstance(bool instance) {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.insert("instance");
    activity.instance = instance;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearDetails() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.erase("details");
    activity.details = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearState() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.erase("state");
    activity.state = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearTimestamps() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.erase("timestamps");
    activity.timestamps = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearParty() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.erase("party");
    activity.party = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearButtons() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.erase("buttons");
    activity.buttons = std::nullopt;
    activity.metadata = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearSecrets() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.erase("secrets");
    activity.secrets = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearInstance() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    activityFields.erase("instance");
    activity.instance = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearLargeImage() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    pendingAssets.large_image = nullptr;
    pendingAssets.large_text = std::nullopt;
    return *this;
}

HieuxyzRPC& HieuxyzRPC::clearSmallImage() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    pendingAssets.small_image = nullptr;
    pendingAssets.small_text = std::nullopt;
    return *this;
}

void HieuxyzRPC::build() {
    onUpdate();
}
void HieuxyzRPC::updateRPC() {
    build();
}

void HieuxyzRPC::clear() {
    {
        std::lock_guard<std::recursive_mutex> lock(stateMutex);
        activity = Activity{};
        activity.platform = "desktop";
        activityFields.clear();
        pendingAssets = PendingAssets{};
        applicationId = "1416676323459469363";
        utils::logger::info("RPC cleared.");
    }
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
    if (assetKey.find("mp:attachments") != 0)
        return std::nullopt;
    size_t exPos = assetKey.find("ex=");
    if (exPos != std::string::npos) {
        size_t end = assetKey.find('&', exPos);
        std::string hex = assetKey.substr(exPos + 3, end - (exPos + 3));
        try {
            return std::stoull(hex, nullptr, 16) * 1000;
        } catch (...) {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): cache lookup key and asset value.
std::string HieuxyzRPC::renewAssetIfNeeded(const std::string& cacheKey,
                                           const std::string& assetKey) {
    auto expiry = getExpiryTime(assetKey);
    auto now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                         std::chrono::system_clock::now().time_since_epoch())
                                         .count());

    if (expiry && *expiry < now + 3600000) {
        std::string messageId;
        {
            std::lock_guard<std::mutex> lock(cacheMutex);
            if (assetMessageIds.count(cacheKey))
                messageId = assetMessageIds[cacheKey];
        }

        if (!messageId.empty()) {
            size_t pos = assetKey.find("mp:attachments/");
            if (pos != std::string::npos) {
                // assetKey = mp:attachments/CHANNEL/ATT_ID/FILENAME
                std::string path = assetKey.substr(pos + 15);
                size_t firstSlash = path.find('/');
                if (firstSlash != std::string::npos) {
                    std::string channelId = path.substr(0, firstSlash);
                    size_t lastSlash = path.rfind('/');
                    std::string filename = path.substr(lastSlash + 1);
                    size_t qPos = filename.find('?');
                    if (qPos != std::string::npos)
                        filename = filename.substr(0, qPos);

                    std::string renewId = channelId + "/" + messageId + "/" + filename;
                    auto newId = imageService.renewImage(renewId);
                    if (newId) {
                        std::lock_guard<std::mutex> lock(cacheMutex);
                        auto entry = resolvedAssetsCache.find(cacheKey);
                        if (entry != resolvedAssetsCache.end() && entry->second == assetKey)
                            entry->second = *newId;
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
            renewalCv.wait_for(lock, std::chrono::minutes(10),
                               [&stop] { return stop.stop_requested(); });
            if (stop.stop_requested())
                break;
            std::map<std::string, std::string> snapshot;
            {
                std::lock_guard<std::mutex> cLock(cacheMutex);
                snapshot = resolvedAssetsCache;
            }

            for (const auto& [k, v] : snapshot) {
                if (stop.stop_requested())
                    break;
                renewAssetIfNeeded(k, v);
            }
        }
    });
}

void HieuxyzRPC::ensureAppAssetsLoaded() {
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (applicationAssetsCache.contains(applicationId))
            return;
    }
    utils::logger::info("Fetching assets for App ID: " + applicationId);
    auto assets = imageService.fetchApplicationAssets(applicationId);
    if (assets.empty())
        return;
    std::map<std::string, std::string> map;
    for (const auto& a : assets)
        map[a.name] = a.id;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (applicationAssetsCache.size() >= MAX_CACHE_SIZE)
            applicationAssetsCache.erase(applicationAssetsCache.begin());
        applicationAssetsCache[applicationId] = map;
    }
    utils::logger::info("Loaded " + std::to_string(assets.size()) + " assets.");
}

std::optional<std::string> HieuxyzRPC::resolveImage(const std::shared_ptr<RpcImage>& img) {
    if (!img)
        return std::nullopt;
    std::string cacheKey = img->getCacheKey();

    if (cacheKey.find("app_asset:") == 0) {
        ensureAppAssetsLoaded();
        std::string name = cacheKey.substr(10);
        std::lock_guard<std::mutex> lock(cacheMutex);
        const auto app = applicationAssetsCache.find(applicationId);
        if (app != applicationAssetsCache.end() && app->second.contains(name)) {
            auto id = app->second.at(name);
            if (resolvedAssetsCache.size() >= MAX_CACHE_SIZE &&
                !resolvedAssetsCache.count(cacheKey)) {
                assetMessageIds.erase(resolvedAssetsCache.begin()->first);
                resolvedAssetsCache.erase(resolvedAssetsCache.begin());
            }
            resolvedAssetsCache[cacheKey] = id;
            return id;
        }
        utils::logger::warn("Asset with name \"" + name + "\" not found for Application ID " +
                            applicationId);
        return std::nullopt;
    }

    {
        std::unique_lock<std::mutex> lock(cacheMutex);
        if (resolvedAssetsCache.count(cacheKey)) {
            std::string val = resolvedAssetsCache[cacheKey];
            lock.unlock();
            return renewAssetIfNeeded(cacheKey, val);
        }
    }

    auto resolved = img->resolve(imageService);
    if (resolved) {
        if (resolved->message_id) {
            std::lock_guard<std::mutex> lock(cacheMutex);
            assetMessageIds[cacheKey] = *resolved->message_id;
            if (!renewalThread.joinable())
                startBackgroundRenewal();
        }

        std::string assetId = resolved->id;
        if (assetId.find("app_asset:") == 0) {
            return resolveImage(std::make_shared<ApplicationImage>(assetId.substr(10)));
        }
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (resolvedAssetsCache.size() >= MAX_CACHE_SIZE && !resolvedAssetsCache.count(cacheKey)) {
            assetMessageIds.erase(resolvedAssetsCache.begin()->first);
            resolvedAssetsCache.erase(resolvedAssetsCache.begin());
        }
        resolvedAssetsCache[cacheKey] = assetId;
        return assetId;
    }
    return std::nullopt;
}

std::optional<Activity> HieuxyzRPC::buildActivity() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    if (activityFields.empty() && !pendingAssets.large_image && !pendingAssets.small_image)
        return std::nullopt;
    Activity finalActivity = activity;

    auto large = resolveImage(pendingAssets.large_image);
    auto small = resolveImage(pendingAssets.small_image);

    if (large || small) {
        ActivityAssets assets;
        assets.large_image = std::move(large);
        assets.large_text = pendingAssets.large_text;
        assets.small_image = std::move(small);
        assets.small_text = pendingAssets.small_text;
        finalActivity.assets = assets;
    }

    finalActivity.application_id = applicationId;
    if (finalActivity.name.empty())
        finalActivity.name = "hieuxyzRPC";
    return finalActivity;
}

HieuxyzRPC& HieuxyzRPC::setType(const std::string& type) {
    std::string lower = type;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    static const std::map<std::string, int> types{{"playing", 0},   {"streaming", 1},
                                                  {"listening", 2}, {"watching", 3},
                                                  {"custom", 4},    {"competing", 5}};
    auto it = types.find(lower);
    return setType(it == types.end() ? 0 : it->second);
}

HieuxyzRPC& HieuxyzRPC::setPlatform(DiscordPlatform platform) {
    // An exhaustive switch is checked by -Wswitch-enum when a platform is added.
    switch (platform) {
    case DiscordPlatform::Desktop:
        return setPlatform("desktop");
    case DiscordPlatform::Android:
        return setPlatform("android");
    case DiscordPlatform::Ios:
        return setPlatform("ios");
    case DiscordPlatform::Samsung:
        return setPlatform("samsung");
    case DiscordPlatform::Xbox:
        return setPlatform("xbox");
    case DiscordPlatform::Ps4:
        return setPlatform("ps4");
    case DiscordPlatform::Ps5:
        return setPlatform("ps5");
    case DiscordPlatform::Embedded:
        return setPlatform("embedded");
    }
    throw std::invalid_argument("Invalid Discord platform");
}

std::optional<std::string> HieuxyzRPC::imageUrl(const std::shared_ptr<RpcImage>& img) {
    if (!img)
        return std::nullopt;
    std::lock_guard<std::mutex> lock(cacheMutex);
    auto it = resolvedAssetsCache.find(img->getCacheKey());
    if (it == resolvedAssetsCache.end())
        return std::nullopt;
    const auto& key = it->second;
    if (key.starts_with("mp:"))
        return "https://media.discordapp.net/" + key.substr(3);
    if (key.starts_with("spotify:"))
        return "https://i.scdn.co/image/" + key.substr(8);
    if (key.starts_with("youtube:"))
        return "https://i.ytimg.com/vi/" + key.substr(8) + "/hqdefault.jpg";
    if (key.starts_with("twitch:"))
        return "https://static-cdn.jtvnw.net/previews-ttv/live_user_" + key.substr(7) + ".png";
    if (!key.starts_with("http"))
        return "https://cdn.discordapp.com/app-assets/" + applicationId + "/" + key + ".png";
    return std::nullopt;
}
std::optional<std::string> HieuxyzRPC::largeImageUrl() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return imageUrl(pendingAssets.large_image);
}
std::optional<std::string> HieuxyzRPC::smallImageUrl() {
    std::lock_guard<std::recursive_mutex> lock(stateMutex);
    return imageUrl(pendingAssets.small_image);
}

} // namespace hieuxyz::rpc

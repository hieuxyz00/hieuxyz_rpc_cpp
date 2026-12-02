#pragma once
#include "../gateway/entities/types.hpp"
#include "ImageService.hpp"
#include "RpcImage.hpp"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

namespace hieuxyz::rpc {

using UpdateCallback = std::function<void()>;
using namespace hieuxyz::gateway::entities;

enum class DiscordPlatform { Desktop, Android, Ios, Samsung, Xbox, Ps4, Ps5, Embedded };

/**
 * @class HieuxyzRPC
 * @brief Class built for creating and managing Discord Rich Presence states.
 * This class uses the Builder pattern, allowing methods to be chained.
 */
class HieuxyzRPC {
  public:
    HieuxyzRPC(ImageService& imageService, UpdateCallback onUpdate);
    ~HieuxyzRPC();

    /**
     * @brief Get the current status set for this RPC instance.
     * @return std::string (e.g., "online", "dnd")
     */
    std::string get_currentStatus() const;

    /**
     * @brief Name the operation (first line of RPC).
     * @param name Name to display.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setName(const std::string& name);

    /**
     * @brief Set details for the operation (second line of RPC).
     * @param details Details to display.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setDetails(const std::string& details);

    /**
     * @brief Set the state for the operation (third line of the RPC).
     * @param state State to display.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setState(const std::string& state);

    /**
     * @brief Set the activity type.
     * @param type The type of activity (e.g. 0: Playing, 1: Streaming, 2: Listening, etc.).
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setType(int type);
    /// Set a case-insensitive activity name; unknown names fall back to Playing.
    HieuxyzRPC& setType(const std::string& type);
    /// Select a supported activity type using enum autocomplete.
    HieuxyzRPC& setType(ActivityType type) {
        return setType(static_cast<int>(type));
    }

    /**
     * @brief Set a start and/or end timestamp for the activity.
     * @param start Unix timestamp (milliseconds) for start time.
     * @param end Unix timestamp (milliseconds) for the end time.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setTimestamps(std::optional<uint64_t> start, std::optional<uint64_t> end);

    /**
     * @brief Set party information for the activity.
     * @param current Current number of players.
     * @param max Maximum number of players.
     * @param id Optional custom party ID. Defaults to 'hieuxyz'.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setParty(uint32_t current, uint32_t max, const std::string& id = "hieuxyz");

    /**
     * @brief Set large image and its caption text.
     * @param img Pointer to RpcImage object.
     * @param text Text displayed when hovering over image.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setLargeImage(std::shared_ptr<RpcImage> img,
                              std::optional<std::string> text = std::nullopt);

    /**
     * @brief Set large image and its caption text using a raw string or URL.
     * @param source String source (URL, asset key, etc.).
     * @param text Text displayed when hovering over image.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setLargeImage(const std::string& source,
                              std::optional<std::string> text = std::nullopt);

    /**
     * @brief Set the small image and its caption text.
     * @param img Pointer to RpcImage object.
     * @param text Text displayed when hovering over image.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setSmallImage(std::shared_ptr<RpcImage> img,
                              std::optional<std::string> text = std::nullopt);

    /**
     * @brief Set the small image and its caption text using a raw string or URL.
     * @param source String source (URL, asset key, etc.).
     * @param text Text displayed when hovering over image.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setSmallImage(const std::string& source,
                              std::optional<std::string> text = std::nullopt);

    /**
     * @brief Set clickable buttons for RPC (up to 2). This will overwrite any existing buttons.
     * @param buttons Vector of pairs {Label, URL}.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setButtons(const std::vector<std::pair<std::string, std::string>>& buttons);

    /**
     * @brief Add a single button to the activity.
     * @param label The text displayed on the button.
     * @param url The URL opened when the button is clicked.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& addButton(const std::string& label, const std::string& url);

    /**
     * @brief Set custom application ID for RPC.
     * @param id Discord app ID (Snowflake string).
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setApplicationId(const std::string& id);

    /**
     * @brief Set the user's status (e.g. online, idle, dnd).
     * @param status Desired status string.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setStatus(const std::string& status);

    /**
     * @brief Set the platform on which the activity is running.
     * @param platform Platform string (e.g. 'desktop', 'xbox').
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setPlatform(const std::string& platform);
    /// Select a platform using enum autocomplete.
    HieuxyzRPC& setPlatform(DiscordPlatform platform);

    /**
     * @brief Set activity flags. Use the ActivityFlags struct for convenience.
     * @param flags A bitwise number representing the flags.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setFlags(uint32_t flags);

    /**
     * @brief Set the sync_id, typically used for Spotify track synchronization.
     * @param syncId The synchronization ID.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setSyncId(const std::string& syncId);

    /**
     * @brief Set secrets for joining, spectating, and matching games.
     * @param join Secret for joining.
     * @param spectate Secret for spectating.
     * @param match Secret for matching.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setSecrets(std::optional<std::string> join, std::optional<std::string> spectate,
                           std::optional<std::string> match);

    /**
     * @brief Marks the activity as a joinable instance for the game.
     * @param instance Whether this activity is a specific instance.
     * @return Reference to self for chaining.
     */
    HieuxyzRPC& setInstance(bool instance);

    /** @brief Removes activity details. */
    HieuxyzRPC& clearDetails();
    /** @brief Removes activity state. */
    HieuxyzRPC& clearState();
    /** @brief Removes timestamps. */
    HieuxyzRPC& clearTimestamps();
    /** @brief Removes party information. */
    HieuxyzRPC& clearParty();
    /** @brief Removes all buttons. */
    HieuxyzRPC& clearButtons();
    /** @brief Removes all secrets. */
    HieuxyzRPC& clearSecrets();
    /** @brief Removes the instance flag. */
    HieuxyzRPC& clearInstance();
    /** @brief Removes the large image and text. */
    HieuxyzRPC& clearLargeImage();
    /** @brief Removes the small image and text. */
    HieuxyzRPC& clearSmallImage();

    /**
     * @brief Builds and sends the presence payload to Discord.
     */
    void build();

    /**
     * @brief Alias for build().
     */
    void updateRPC();

    /**
     * @brief Clears the Rich Presence from the user's profile and resets the builder.
     */
    void clear();

    /**
     * @brief Manually clear the asset cache to free memory.
     */
    void clearCache();

    /**
     * @brief Permanently destroy this RPC instance.
     * Stops renewal timers and clears memory.
     */
    void destroy();
    /// Stop periodic attachment renewal while retaining cached assets.
    void stopBackgroundRenewal();
    /// Return the resolved large-image URL, or nullopt before resolution.
    std::optional<std::string> largeImageUrl();
    /// Return the resolved small-image URL, or nullopt before resolution.
    std::optional<std::string> smallImageUrl();

    /**
     * @brief Internal method to construct the Activity object.
     * @return std::optional<Activity> or nullopt if empty.
     */
    std::optional<Activity> buildActivity();

  private:
    ImageService imageService;
    UpdateCallback onUpdate;
    Activity activity;
    std::set<std::string> activityFields;
    mutable std::recursive_mutex stateMutex;
    std::string status = "online";
    std::string applicationId = "1416676323459469363";

    struct PendingAssets {
        std::shared_ptr<RpcImage> large_image;
        std::optional<std::string> large_text;
        std::shared_ptr<RpcImage> small_image;
        std::optional<std::string> small_text;
    } pendingAssets;

    std::map<std::string, std::string> resolvedAssetsCache;
    std::map<std::string, std::string> assetMessageIds;
    std::map<std::string, std::map<std::string, std::string>> applicationAssetsCache;
    std::mutex cacheMutex;
    const size_t MAX_CACHE_SIZE = 50;
    std::condition_variable renewalCv;
    std::mutex renewalMutex;
    std::jthread renewalThread;

    std::string sanitize(const std::string& str, size_t len = 128);
    void startBackgroundRenewal();
    std::optional<uint64_t> getExpiryTime(const std::string& assetKey);
    std::string renewAssetIfNeeded(const std::string& cacheKey, const std::string& assetKey);
    void ensureAppAssetsLoaded();
    std::optional<std::string> resolveImage(const std::shared_ptr<RpcImage>& img);
    std::optional<std::string> imageUrl(const std::shared_ptr<RpcImage>& img);
};

} // namespace hieuxyz::rpc

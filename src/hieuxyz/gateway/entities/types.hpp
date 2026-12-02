#pragma once
#include "OpCode.hpp"
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace hieuxyz::gateway::entities {

using json = nlohmann::json;

/**
 * @brief Flags for activities, used with `.setFlags()`.
 * Represents bitwise flags for the activity.
 */
struct ActivityFlags {
    static constexpr uint32_t INSTANCE = 1U << 0;
    static constexpr uint32_t JOIN = 1U << 1;
    static constexpr uint32_t SPECTATE = 1U << 2;
    static constexpr uint32_t JOIN_REQUEST = 1U << 3;
    static constexpr uint32_t SYNC = 1U << 4;
    static constexpr uint32_t PLAY = 1U << 5;
    static constexpr uint32_t PARTY_PRIVACY_FRIENDS = 1U << 6;
    static constexpr uint32_t PARTY_PRIVACY_VOICE_CHANNEL = 1U << 7;
    static constexpr uint32_t EMBEDDED = 1U << 8;
};

/**
 * @brief Enum representing the type of activity.
 */
enum class ActivityType : int {
    Playing = 0,
    Streaming = 1,
    Listening = 2,
    Watching = 3,
    Custom = 4,
    Competing = 5
};

/**
 * @brief User flags in Discord (Badges).
 */
enum UserFlags : uint64_t {
    STAFF = 1ULL << 0,
    PARTNER = 1ULL << 1,
    HYPESQUAD = 1ULL << 2,
    BUG_HUNTER_LEVEL_1 = 1ULL << 3,
    HYPESQUAD_ONLINE_HOUSE_1 = 1ULL << 6, // Bravery
    HYPESQUAD_ONLINE_HOUSE_2 = 1ULL << 7, // Brilliance
    HYPESQUAD_ONLINE_HOUSE_3 = 1ULL << 8, // Balance
    PREMIUM_EARLY_SUPPORTER = 1ULL << 9,
    TEAM_PSEUDO_USER = 1ULL << 10,
    BUG_HUNTER_LEVEL_2 = 1ULL << 14,
    VERIFIED_BOT = 1ULL << 16,
    VERIFIED_DEVELOPER = 1ULL << 17,
    CERTIFIED_MODERATOR = 1ULL << 18,
    BOT_HTTP_INTERACTIONS = 1ULL << 19,
    ACTIVE_DEVELOPER = 1ULL << 22
};

struct ActivityParty {
    std::optional<std::string> id;
    std::optional<std::vector<uint32_t>> size;

    friend void to_json(json& j, const ActivityParty& p) {
        j = json::object();
        if (p.id)
            j["id"] = *p.id;
        if (p.size)
            j["size"] = *p.size;
    }
};

struct ActivityTimestamps {
    std::optional<uint64_t> start;
    std::optional<uint64_t> end;

    friend void to_json(json& j, const ActivityTimestamps& t) {
        j = json::object();
        if (t.start)
            j["start"] = *t.start;
        if (t.end)
            j["end"] = *t.end;
    }
};

struct ActivityAssets {
    std::optional<std::string> large_image;
    std::optional<std::string> large_text;
    std::optional<std::string> small_image;
    std::optional<std::string> small_text;

    friend void to_json(json& j, const ActivityAssets& a) {
        j = json::object();
        if (a.large_image)
            j["large_image"] = *a.large_image;
        if (a.large_text)
            j["large_text"] = *a.large_text;
        if (a.small_image)
            j["small_image"] = *a.small_image;
        if (a.small_text)
            j["small_text"] = *a.small_text;
    }
};

struct ActivitySecrets {
    std::optional<std::string> join;
    std::optional<std::string> spectate;
    std::optional<std::string> match;

    friend void to_json(json& j, const ActivitySecrets& s) {
        j = json::object();
        if (s.join)
            j["join"] = *s.join;
        if (s.spectate)
            j["spectate"] = *s.spectate;
        if (s.match)
            j["match"] = *s.match;
    }
};

struct ActivityMetadata {
    std::vector<std::string> button_urls;
    friend void to_json(json& j, const ActivityMetadata& m) {
        j["button_urls"] = m.button_urls;
    }
};

struct Activity {
    std::string name;
    int type = 0;
    std::optional<std::string> application_id;
    std::optional<std::string> details;
    std::optional<std::string> state;
    std::optional<std::string> platform;
    std::optional<bool> instance;
    std::optional<uint32_t> flags;
    std::optional<std::string> sync_id;
    std::optional<ActivityParty> party;
    std::optional<ActivityTimestamps> timestamps;
    std::optional<ActivityAssets> assets;
    std::optional<ActivitySecrets> secrets;
    std::optional<std::vector<std::string>> buttons;
    std::optional<ActivityMetadata> metadata;

    friend void to_json(json& j, const Activity& a) {
        j = json{{"name", a.name}, {"type", a.type}};
        if (a.application_id)
            j["application_id"] = *a.application_id;
        if (a.details)
            j["details"] = *a.details;
        if (a.state)
            j["state"] = *a.state;
        if (a.platform)
            j["platform"] = *a.platform;
        if (a.instance)
            j["instance"] = *a.instance;
        if (a.flags)
            j["flags"] = *a.flags;
        if (a.sync_id)
            j["sync_id"] = *a.sync_id;
        if (a.party)
            j["party"] = *a.party;
        if (a.timestamps)
            j["timestamps"] = *a.timestamps;
        if (a.assets)
            j["assets"] = *a.assets;
        if (a.secrets)
            j["secrets"] = *a.secrets;
        if (a.buttons)
            j["buttons"] = *a.buttons;
        if (a.metadata)
            j["metadata"] = *a.metadata;
    }
};

struct PresenceUpdatePayload {
    uint64_t since;
    std::vector<Activity> activities;
    std::string status;
    bool afk;

    friend void to_json(json& j, const PresenceUpdatePayload& p) {
        j = json{
            {"since", p.since}, {"activities", p.activities}, {"status", p.status}, {"afk", p.afk}};
    }
};

struct DiscordUser {
    std::string id;
    std::string username;
    std::string discriminator;
    std::optional<std::string> global_name;
    std::optional<std::string> avatar;
    std::optional<std::string> email;
    std::optional<std::string> phone;
    std::optional<uint64_t> flags;
    std::optional<int> premium_type;
    json raw;

    static DiscordUser from_json(const json& j) {
        DiscordUser u;
        u.id = j.value("id", "");
        u.username = j.value("username", "");
        u.discriminator = j.value("discriminator", "");
        if (j.contains("global_name") && !j["global_name"].is_null())
            u.global_name = j["global_name"];
        if (j.contains("avatar") && !j["avatar"].is_null())
            u.avatar = j["avatar"];
        if (j.contains("email") && !j["email"].is_null())
            u.email = j["email"];
        if (j.contains("phone") && !j["phone"].is_null())
            u.phone = j["phone"];
        if (j.contains("flags") && !j["flags"].is_null())
            u.flags = j["flags"];
        if (j.contains("premium_type") && !j["premium_type"].is_null())
            u.premium_type = j["premium_type"];
        u.raw = j;
        return u;
    }
};

struct GatewayPayload {
    OpCode op;
    json d;
    std::optional<uint64_t> s;
    std::optional<std::string> t;
};

} // namespace hieuxyz::gateway::entities

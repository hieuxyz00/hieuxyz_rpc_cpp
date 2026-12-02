#pragma once
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

namespace hieuxyz::gateway::entities {

/**
 * @struct ClientProperties
 * @brief Properties sent in the Identify payload for client spoofing.
 */
struct ClientProperties {
    std::string os;
    std::string browser;
    std::string device;
};

/**
 * @struct IdentifyPayload
 * @brief Payload sent to the Discord Gateway to authenticate.
 */
struct IdentifyPayload {
    std::string token;
    uint32_t capabilities;
    uint32_t large_threshold;
    ClientProperties properties;
    bool compress;

    friend void to_json(nlohmann::json& j, const IdentifyPayload& p) {
        j = nlohmann::json{{"token", p.token},
                           {"capabilities", p.capabilities},
                           {"large_threshold", p.large_threshold},
                           {"properties",
                            {{"os", p.properties.os},
                             {"browser", p.properties.browser},
                             {"device", p.properties.device}}},
                           {"compress", p.compress}};
    }
};

inline IdentifyPayload getIdentifyPayload(const std::string& token,
                                          const std::optional<ClientProperties>& props) {
    ClientProperties defaultProps{"Windows", "Discord Client", "hieuxyz_rpc_cpp"};

    if (props) {
        if (!props->os.empty())
            defaultProps.os = props->os;
        if (!props->browser.empty())
            defaultProps.browser = props->browser;
        if (!props->device.empty())
            defaultProps.device = props->device;
    }

    return {token, 65, 50, defaultProps, true};
}

} // namespace hieuxyz::gateway::entities

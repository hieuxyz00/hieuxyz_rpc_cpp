#pragma once
#include "entities/identify.hpp"
#include "entities/types.hpp"
#include <boost/asio/ssl/context.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace hieuxyz::gateway {
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;

struct DiscordWebSocketOptions {
    /// Retry normal close code 1000 as well as transient failures.
    bool alwaysReconnect = false;
    /// Optional OS, browser and device sent during IDENTIFY.
    std::optional<entities::ClientProperties> properties;
    /// Per-attempt deadline through READY/RESUMED, in milliseconds.
    uint64_t connectionTimeout = 30000;
    /// Gateway endpoint; TLS peer and hostname verification remain enabled.
    std::string gatewayUrl = "wss://gateway.discord.gg/";
    /// Initial retry delay in milliseconds.
    uint64_t reconnectDelay = 5000;
    /// Maximum retry delay in milliseconds.
    uint64_t maxReconnectDelay = 60000;
};

/**
 * @class DiscordWebSocket
 * @brief Manages Discord Gateway authentication, heartbeats and session resumption.
 * Uses Boost.Beast and TLS, with bounded zlib payload decompression.
 * All state and IO run on one strand; each attempt owns its socket and buffers.
 */
class DiscordWebSocket : public std::enable_shared_from_this<DiscordWebSocket> {
  public:
    /**
     * @brief Create a gateway without connecting. Own it through shared_ptr.
     * @param ioc IO context to run connection callbacks.
     * @param ctx TLS context, which must outlive this gateway.
     * @param token Discord user authentication token.
     * @param options Connection, identify and retry settings.
     * @param onReady Called after READY with the authenticated user.
     * @param onError Called on a terminal connection error.
     * @throws std::invalid_argument If the token or timeout settings are invalid.
     */
    DiscordWebSocket(net::io_context& ioc, ssl::context& ctx, std::string token,
                     DiscordWebSocketOptions options,
                     std::function<void(entities::DiscordUser)> onReady,
                     std::function<void(std::string)> onError = {});
    ~DiscordWebSocket();
    /// Start connecting, resuming an existing session when possible. Repeated calls are safe.
    void connect();
    /// Close the socket; force disables retries even with alwaysReconnect enabled.
    void close(bool force = false);
    /// Queue the latest presence for sending when ready and replay after reconnect.
    void sendActivity(entities::PresenceUpdatePayload presence);

  private:
    struct Connection;
    ssl::context& ctx_;
    net::strand<net::io_context::executor_type> strand_;
    std::shared_ptr<Connection> connection_;
    std::shared_ptr<net::steady_timer> retryTimer_;
    std::string token_;
    DiscordWebSocketOptions options_;
    std::function<void(entities::DiscordUser)> onReady_;
    std::function<void(std::string)> onError_;
    std::optional<entities::DiscordUser> user_;
    std::string sessionId_, resumeUrl_;
    std::optional<uint64_t> sequence_;
    std::optional<nlohmann::json> presence_;
    bool active_ = false, permanentClose_ = false;
    uint64_t retryDelay_ = 5000;
    void begin();
    void finish(const std::shared_ptr<Connection>&, int code);
    void processMessage(const std::shared_ptr<Connection>&, const std::string&);
    void sendJson(const nlohmann::json&);
};
} // namespace hieuxyz::gateway

#pragma once
#include <string>
#include <memory>
#include <functional>
#include <vector>
#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/asio/strand.hpp>
#include <boost/asio/ip/tcp.hpp>
#include "entities/types.hpp"
#include "entities/identify.hpp"
#include <zlib.h>

namespace hieuxyz::gateway {

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;
using tcp = boost::asio::ip::tcp;

struct DiscordWebSocketOptions {
    bool alwaysReconnect;
    std::optional<entities::ClientProperties> properties;
    uint64_t connectionTimeout;
};

/**
 * @class DiscordWebSocket
 * @brief Manages WebSocket connection to Discord Gateway using Boost.Beast and SSL.
 * Handles heartbeating, identification, resuming, and zlib decompression.
 */
class DiscordWebSocket : public std::enable_shared_from_this<DiscordWebSocket> {
public:
    DiscordWebSocket(net::io_context& ioc, ssl::context& ctx, std::string token, DiscordWebSocketOptions options, std::function<void(entities::DiscordUser)> onReady);
    ~DiscordWebSocket();

    void connect();
    void close(bool force = false);
    void sendActivity(entities::PresenceUpdatePayload presence);

private:
    net::io_context& ioc_;
    ssl::context& ctx_;
    std::unique_ptr<websocket::stream<beast::ssl_stream<beast::tcp_stream>>> ws_;
    net::strand<net::io_context::executor_type> strand_;
    tcp::resolver resolver_;
    beast::flat_buffer buffer_;
    std::string token_;
    DiscordWebSocketOptions options_;
    std::function<void(entities::DiscordUser)> onReadyCallback_;
    std::string sessionId_;
    std::string resumeUrl_;
    std::optional<uint64_t> sequence_;
    bool heartbeating_ = false;
    std::shared_ptr<net::steady_timer> heartbeatTimer_;
    uint64_t heartbeatIntervalMs_ = 0;
    bool lastHeartbeatAck_ = true;
    bool isReconnecting_ = false;
    bool permanentClose_ = false;
    z_stream zstream_;
    bool zlibInitialized_ = false;
    std::vector<char> zlibBuffer_;
    void on_resolve(beast::error_code ec, tcp::resolver::results_type results);
    void on_connect(beast::error_code ec, tcp::resolver::results_type::endpoint_type ep);
    void on_ssl_handshake(beast::error_code ec);
    void on_handshake(beast::error_code ec);
    void on_read(beast::error_code ec, std::size_t bytes_transferred);
    void on_write(beast::error_code ec, std::size_t bytes_transferred);
    void on_close(beast::error_code ec);
    void processMessage(const std::string& msg);
    void startHeartbeat(uint64_t interval);
    void on_heartbeat(beast::error_code ec);
    void sendHeartbeat();
    void identify();
    void resume();
    void sendJson(const nlohmann::json& j);
    bool shouldReconnect(int code);
    std::string decompress(const char* data, size_t len);
};

}
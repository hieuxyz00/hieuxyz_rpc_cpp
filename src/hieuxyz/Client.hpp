#pragma once
#include "gateway/DiscordWebSocket.hpp"
#include "gateway/entities/identify.hpp"
#include "rpc/HieuxyzRPC.hpp"
#include "rpc/ImageService.hpp"
#include <boost/asio/io_context.hpp>
#include <boost/asio/ssl/context.hpp>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <vector>

namespace hieuxyz {

struct ClientOptions {
    /// Discord user authentication token.
    std::string token;
    /// Override the image upload/proxy service.
    std::optional<std::string> apiBaseUrl;
    /// Retry normal closes as well as transient failures.
    bool alwaysReconnect = false;
    /// Optional OS, browser and device sent during identification.
    std::optional<gateway::entities::ClientProperties> properties;
    /// Per-attempt deadline through READY/RESUMED, in milliseconds.
    uint64_t connectionTimeout = 30000;
    /// Gateway endpoint; defaults to the public Discord Gateway.
    std::string gatewayUrl = "wss://gateway.discord.gg/";
    /// Initial retry delay in milliseconds.
    uint64_t reconnectDelay = 5000;
    /// Maximum retry delay in milliseconds.
    uint64_t maxReconnectDelay = 60000;
};

/**
 * @class Client
 * @brief Main entry point. Manages WebSocket, RPCs, and User Profiling.
 */
class Client : public std::enable_shared_from_this<Client> {
  public:
    /// Create a client with an immediately usable default RPC builder.
    static std::shared_ptr<Client> create(ClientOptions options);
    ~Client();
    std::shared_ptr<rpc::HieuxyzRPC> rpc;
    std::optional<gateway::entities::DiscordUser> user;
    /// Block until READY; throw on a terminal startup error. Call once per client.
    void run();
    /// Add an independent activity builder to this client's aggregate presence.
    std::shared_ptr<rpc::HieuxyzRPC> createRPC();
    /// Remove and destroy one builder, then refresh the aggregate presence.
    void removeRPC(const std::shared_ptr<rpc::HieuxyzRPC>& rpcInstance);
    /// Close the gateway. Use force=true for final shutdown and resource cleanup.
    void close(bool force = false);

  private:
    Client(ClientOptions options);
    ClientOptions options;
    rpc::ImageService imageService;
    boost::asio::io_context ioc;
    boost::asio::ssl::context ctx{boost::asio::ssl::context::tlsv12_client};
    std::shared_ptr<gateway::DiscordWebSocket> websocket;
    std::vector<std::shared_ptr<rpc::HieuxyzRPC>> rpcs;
    std::mutex rpcMutex;
    std::jthread ioThread;
    void sendAllActivities();
    std::mutex readyMutex;
    std::mutex sendMutex;
    std::condition_variable readyCv;
    bool isReady = false;
    std::string readyError;
    void printAbout();
    void logUserProfile(const gateway::entities::DiscordUser& user);
    void printDynamicTree(const nlohmann::json& obj, const std::string& prefix = "",
                          const std::string& parentId = "");
    std::string formatFlags(uint64_t flags);
    std::string formatValue(const std::string& key, const nlohmann::json& value,
                            const std::string& parentId);
};

} // namespace hieuxyz

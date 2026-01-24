#pragma once
#include <memory>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <boost/asio/io_context.hpp>
#include <boost/asio/ssl/context.hpp>
#include <nlohmann/json.hpp>
#include "gateway/DiscordWebSocket.hpp"
#include "rpc/HieuxyzRPC.hpp"
#include "rpc/ImageService.hpp"
#include "gateway/entities/identify.hpp"

namespace hieuxyz {

struct ClientOptions {
    std::string token;
    std::optional<std::string> apiBaseUrl;
    bool alwaysReconnect = false;
    std::optional<gateway::entities::ClientProperties> properties;
    uint64_t connectionTimeout = 30000;
};

/**
 * @class Client
 * @brief Main entry point. Manages WebSocket, RPCs, and User Profiling.
 */
class Client : public std::enable_shared_from_this<Client> {
public:
    static std::shared_ptr<Client> create(ClientOptions options);
    std::shared_ptr<rpc::HieuxyzRPC> rpc;
    std::optional<gateway::entities::DiscordUser> user;
    void run(); 
    std::shared_ptr<rpc::HieuxyzRPC> createRPC();
    void removeRPC(std::shared_ptr<rpc::HieuxyzRPC> rpcInstance);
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
    std::condition_variable readyCv;
    bool isReady = false;
    void printAbout();
    void logUserProfile(const gateway::entities::DiscordUser& user);
    void printDynamicTree(const nlohmann::json& obj, const std::string& prefix = "", const std::string& parentId = "");
    std::string formatFlags(uint64_t flags);
    std::string formatValue(const std::string& key, const nlohmann::json& value, const std::string& parentId);
};

}
#include "Client.hpp"
#include "utils/logger.hpp"
#include <algorithm>
#include <future>
#include <iomanip>
#include <iostream>

namespace hieuxyz {

using json = nlohmann::json;

std::shared_ptr<Client> Client::create(ClientOptions options) {
    auto client = std::shared_ptr<Client>(new Client(std::move(options)), [](Client* client) {
        // A callback may release the last reference on the IO thread. Join it from
        // a separate thread so the context remains alive until run() returns.
        if (client->ioThread.joinable() && client->ioThread.get_id() == std::this_thread::get_id())
            std::thread([client] { delete client; }).detach();
        else
            delete client;
    });
    client->rpc = client->createRPC();
    return client;
}

Client::~Client() {
    ioc.stop();
    if (ioThread.joinable()) {
        ioThread.join();
    }
    for (auto& item : rpcs)
        item->destroy();
}

Client::Client(ClientOptions opt) : options(std::move(opt)), imageService(options.apiBaseUrl) {
    if (options.token.empty())
        throw std::runtime_error("Token is required");

    ctx.set_default_verify_paths();
    printAbout();
}

void Client::printAbout() {
    std::cout << R"(
  _     _                               
 | |__ (_) ___ _   ___  ___   _ ______  
 | '_ \| |/ _ \ | | \ \/ / | | |_  /  
 | | | | |  __/ |_| |>  <| |_| |/ /   
 |_| |_|_|\___|\__,_/_/\_\\__, /___|  
                          |___/       
  hieuxyz_rpc v0.0.2
  A powerful Discord Rich Presence library for cpp.
  Developed by: hieuxyz
        )" << '\n';
}

void Client::run() {
    auto weak_self = weak_from_this();
    websocket = std::make_shared<gateway::DiscordWebSocket>(
        ioc, ctx, options.token,
        gateway::DiscordWebSocketOptions{options.alwaysReconnect, options.properties,
                                         options.connectionTimeout, options.gatewayUrl,
                                         options.reconnectDelay, options.maxReconnectDelay},
        [weak_self](const gateway::entities::DiscordUser& u) {
            if (auto self = weak_self.lock()) {
                self->user = u;
                self->logUserProfile(u);
                {
                    std::lock_guard<std::mutex> lk(self->readyMutex);
                    self->isReady = true;
                }
                self->readyCv.notify_all();
                self->sendAllActivities();
            }
        },
        [weak_self](std::string error) {
            if (auto self = weak_self.lock()) {
                {
                    std::lock_guard<std::mutex> lock(self->readyMutex);
                    self->readyError = std::move(error);
                }
                self->readyCv.notify_all();
            }
        });

    websocket->connect();

    ioThread = std::jthread([this]() {
        boost::asio::executor_work_guard<boost::asio::io_context::executor_type> work =
            boost::asio::make_work_guard(ioc);
        ioc.run();
    });

    utils::logger::info("Waiting for Discord session to be ready...");
    std::unique_lock<std::mutex> lk(readyMutex);
    readyCv.wait(lk, [this] { return isReady || !readyError.empty(); });
    if (!readyError.empty())
        throw std::runtime_error(readyError);
    utils::logger::info("Client is ready to send Rich Presence updates.");
}

std::string Client::formatFlags(uint64_t flags) {
    using namespace gateway::entities;
    std::vector<std::string> names;
    if (flags & UserFlags::STAFF)
        names.push_back("Staff");
    if (flags & UserFlags::PARTNER)
        names.push_back("Partner");
    if (flags & UserFlags::HYPESQUAD)
        names.push_back("HypeSquad");
    if (flags & UserFlags::BUG_HUNTER_LEVEL_1)
        names.push_back("BugHunter I");
    if (flags & UserFlags::HYPESQUAD_ONLINE_HOUSE_1)
        names.push_back("Bravery");
    if (flags & UserFlags::HYPESQUAD_ONLINE_HOUSE_2)
        names.push_back("Brilliance");
    if (flags & UserFlags::HYPESQUAD_ONLINE_HOUSE_3)
        names.push_back("Balance");
    if (flags & UserFlags::PREMIUM_EARLY_SUPPORTER)
        names.push_back("EarlySupporter");
    if (flags & UserFlags::BUG_HUNTER_LEVEL_2)
        names.push_back("BugHunter II");
    if (flags & UserFlags::VERIFIED_DEVELOPER)
        names.push_back("VerifiedDev");
    if (flags & UserFlags::CERTIFIED_MODERATOR)
        names.push_back("CertifiedMod");
    if (flags & UserFlags::ACTIVE_DEVELOPER)
        names.push_back("ActiveDev");

    std::string listStr = "None";
    if (!names.empty()) {
        listStr = "";
        for (size_t i = 0; i < names.size(); ++i) {
            listStr += names[i];
            if (i < names.size() - 1)
                listStr += ", ";
        }
    }
    return std::to_string(flags) + " \x1b[36m[" + listStr + "]\x1b[0m";
}

std::string Client::formatValue(const std::string& key, const json& val,
                                const std::string& parentId) {
    if (val.is_null())
        return "\x1b[90mnull\x1b[0m";

    if (key == "email" || key == "phone") {
        return "\x1b[90m<Hidden>\x1b[0m";
    }
    if (key == "avatar" || key == "banner") {
        std::string s = val.get<std::string>();
        std::string ext = (s.rfind("a_", 0) == 0) ? "gif" : "png";
        std::string url = parentId.empty() ? ""
                                           : "https://cdn.discordapp.com/" + key + "s/" + parentId +
                                                 "/" + s + "." + ext;
        return "\"" + s + "\" " + (url.empty() ? "" : "(\x1b[34m" + url + "\x1b[0m)");
    }
    if (key == "accent_color") {
        uint64_t c = val.get<uint64_t>();
        std::stringstream ss;
        ss << std::hex << std::uppercase << std::setfill('0') << std::setw(6) << c;
        return std::to_string(c) + " (\x1b[33m#" + ss.str() + "\x1b[0m)";
    }
    if (key == "banner_color") {
        return "\x1b[33m" + val.get<std::string>() + "\x1b[0m";
    }
    if (key == "premium_type") {
        int t = val.get<int>();
        std::string type = "Unknown";
        if (t == 0)
            type = "None";
        else if (t == 1)
            type = "Classic";
        else if (t == 2)
            type = "Nitro";
        else if (t == 3)
            type = "Basic";
        return std::to_string(t) + " (\x1b[32m" + type + "\x1b[0m)";
    }
    if (key == "flags" || key == "public_flags") {
        return formatFlags(val.get<uint64_t>());
    }

    if (val.is_string())
        return "\"\x1b[32m" + val.get<std::string>() + "\x1b[0m\"";
    if (val.is_boolean())
        return val.get<bool>() ? "\x1b[32mtrue\x1b[0m" : "\x1b[31mfalse\x1b[0m";
    if (val.is_number())
        return "\x1b[33m" + val.dump() + "\x1b[0m";

    return val.dump();
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): recursive tree prefix and user ID.
void Client::printDynamicTree(const json& obj, const std::string& prefix,
                              const std::string& parentId) {
    if (!obj.is_object())
        return;
    std::vector<std::string> keys;
    for (auto& el : obj.items())
        keys.push_back(el.key());

    for (size_t i = 0; i < keys.size(); ++i) {
        const std::string& key = keys[i];
        const auto& value = obj[key];
        bool isLast = (i == keys.size() - 1);

        std::string connector = isLast ? "└── " : "├── ";
        std::string childPrefix = prefix + (isLast ? "    " : "│   ");

        bool isObj = value.is_object();
        bool isArr = value.is_array();

        if (isObj) {
            std::cout << prefix << connector << "\x1b[1m" << key << "\x1b[0m\n";
            printDynamicTree(value, childPrefix, parentId);
        } else if (isArr) {
            std::string display;
            if (value.empty())
                display = "[Array(0)]";
            else if (!value[0].is_object() && !value[0].is_array()) {
                display = "[ " + value.dump().substr(1, value.dump().size() - 2) + " ]";
            } else {
                display = "[Array(" + std::to_string(value.size()) + ")]";
            }
            std::cout << prefix << connector << key << ": " << display << '\n';
        } else {
            std::string display = formatValue(key, value, parentId);
            std::cout << prefix << connector << key << ": " << display << '\n';
        }
    }
}

void Client::logUserProfile(const gateway::entities::DiscordUser& user) {
    utils::logger::info("-> User Data:");
    std::string uid = user.id;
    printDynamicTree(user.raw, "", uid);
}

std::shared_ptr<rpc::HieuxyzRPC> Client::createRPC() {
    auto weak_self = weak_from_this();
    auto newRpc = std::make_shared<rpc::HieuxyzRPC>(imageService, [weak_self]() {
        if (auto self = weak_self.lock()) {
            self->sendAllActivities();
        }
    });

    std::lock_guard<std::mutex> lock(rpcMutex);
    rpcs.push_back(newRpc);
    return newRpc;
}

void Client::removeRPC(const std::shared_ptr<rpc::HieuxyzRPC>& rpcInstance) {
    bool removed = false;
    {
        std::lock_guard<std::mutex> lock(rpcMutex);
        auto it = std::find(rpcs.begin(), rpcs.end(), rpcInstance);
        if (it != rpcs.end()) {
            (*it)->destroy();
            rpcs.erase(it);
            removed = true;
        }
    }
    if (removed)
        sendAllActivities();
}

void Client::sendAllActivities() {
    std::lock_guard<std::mutex> sendLock(sendMutex);
    std::vector<std::future<std::optional<gateway::entities::Activity>>> futures;

    {
        std::lock_guard<std::mutex> lock(rpcMutex);
        for (auto& r : rpcs) {
            futures.push_back(std::async(std::launch::async, [r]() { return r->buildActivity(); }));
        }
    }

    std::vector<gateway::entities::Activity> list;
    std::string status = "online";

    for (auto& f : futures) {
        auto act = f.get();
        if (act)
            list.push_back(*act);
    }

    {
        std::lock_guard<std::mutex> lock(rpcMutex);
        if (!rpcs.empty())
            status = rpcs.back()->get_currentStatus();
    }

    gateway::entities::PresenceUpdatePayload payload{0, list, status, true};

    if (websocket)
        websocket->sendActivity(payload);
}

void Client::close(bool force) {
    if (websocket)
        websocket->close(force);
    {
        std::lock_guard<std::mutex> readyLock(readyMutex);
        readyError = "Client closed";
    }
    readyCv.notify_all();
    if (!force && options.alwaysReconnect)
        return;
    ioc.stop();
    if (ioThread.joinable() && ioThread.get_id() != std::this_thread::get_id())
        ioThread.join();
    if (!ioThread.joinable()) {
        // Execute the queued gateway teardown and cancellation completions after
        // the worker has joined, so close(true) releases sockets immediately.
        ioc.restart();
        while (ioc.poll() != 0) {
        }
        ioc.stop();
    }
    std::lock_guard<std::mutex> lock(rpcMutex);
    for (auto& r : rpcs)
        r->destroy();
    rpcs.clear();
}

} // namespace hieuxyz

#include "DiscordWebSocket.hpp"
#include "../utils/logger.hpp"
#include <algorithm>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl/host_name_verification.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <deque>
#include <random>
#include <regex>
#include <zlib.h>

namespace hieuxyz::gateway {
namespace beast = boost::beast;
namespace websocket = beast::websocket;
using tcp = net::ip::tcp;
using namespace entities;

struct DiscordWebSocket::Connection : std::enable_shared_from_this<Connection> {
    std::weak_ptr<DiscordWebSocket> owner;
    websocket::stream<beast::ssl_stream<beast::tcp_stream>> ws;
    tcp::resolver resolver;
    net::steady_timer deadline, heartbeat;
    beast::flat_buffer buffer;
    std::deque<std::shared_ptr<std::string>> writes;
    std::string host, authority, port, target;
    bool finished = false, ready = false, ack = true;
    uint64_t interval = 0, retryFloor = 0;

    explicit Connection(const std::shared_ptr<DiscordWebSocket>& parent)
        : owner(parent), ws(parent->strand_, parent->ctx_), resolver(parent->strand_),
          deadline(parent->strand_), heartbeat(parent->strand_) {}

    void fail(int code = 1006) {
        if (auto parent = owner.lock())
            parent->finish(shared_from_this(), code);
    }
    void start(const std::string& url, uint64_t timeout) {
        // Require TLS and verify the actual resume host, including its certificate.
        static const std::regex pattern(
            R"(^wss://(\[[^\]]+\]|[^/:?#]+)(?::([0-9]+))?([^?#]*)(?:\?[^#]*)?$)");
        std::smatch match;
        if (!std::regex_match(url, match, pattern)) {
            fail(4012);
            return;
        }
        host = match[1];
        port = match[2].matched ? match[2].str() : "443";
        authority = host + (port == "443" ? "" : ":" + port);
        if (host.front() == '[')
            host = host.substr(1, host.size() - 2);
        target = match[3].str().empty() ? "/" : match[3].str();
        target += "?v=10&encoding=json"; // No transport compression requested.
        ws.next_layer().set_verify_mode(ssl::verify_peer);
        ws.next_layer().set_verify_callback(ssl::host_name_verification(host));
        if (!SSL_set_tlsext_host_name(ws.next_layer().native_handle(), host.c_str())) {
            fail();
            return;
        }
        ws.read_message_max(std::size_t{8} * 1024 * 1024);
        deadline.expires_after(std::chrono::milliseconds(timeout));
        auto self = shared_from_this();
        deadline.async_wait([self](beast::error_code ec) {
            if (!ec)
                self->fail();
        });
        resolver.async_resolve(
            host, port, [self](beast::error_code ec, const tcp::resolver::results_type& endpoints) {
                if (self->finished)
                    return;
                if (ec) {
                    self->fail();
                    return;
                }
                beast::get_lowest_layer(self->ws).async_connect(
                    endpoints, [self](beast::error_code ec, const tcp::endpoint&) {
                        if (self->finished)
                            return;
                        if (ec) {
                            self->fail();
                            return;
                        }
                        self->ws.next_layer().async_handshake(
                            ssl::stream_base::client, [self](beast::error_code ec) {
                                if (self->finished)
                                    return;
                                if (ec) {
                                    self->fail();
                                    return;
                                }
                                self->ws.async_handshake(self->authority, self->target,
                                                         [self](beast::error_code ec) {
                                                             if (self->finished)
                                                                 return;
                                                             if (ec) {
                                                                 self->fail();
                                                                 return;
                                                             }
                                                             self->read();
                                                         });
                            });
                    });
            });
    }
    void read() {
        auto self = shared_from_this();
        ws.async_read(buffer, [self](beast::error_code ec, std::size_t) {
            if (self->finished)
                return;
            if (ec) {
                self->fail(ec == websocket::error::closed ? static_cast<int>(self->ws.reason().code)
                                                          : 1006);
                return;
            }
            auto data = beast::buffers_to_string(self->buffer.data());
            self->buffer.consume(self->buffer.size());
            if (self->ws.got_binary()) {
                // Independent zlib payloads (zlib-stream is deliberately not negotiated).
                z_stream stream{};
                if (inflateInit(&stream) != Z_OK) {
                    self->fail();
                    return;
                }
                stream.next_in = reinterpret_cast<Bytef*>(data.data());
                stream.avail_in = static_cast<uInt>(data.size());
                std::string output;
                char chunk[16384];
                int status;
                do {
                    stream.next_out = reinterpret_cast<Bytef*>(chunk);
                    stream.avail_out = sizeof(chunk);
                    status = inflate(&stream, Z_NO_FLUSH);
                    output.append(chunk, sizeof(chunk) - stream.avail_out);
                } while (status == Z_OK && output.size() <= std::size_t{8} * 1024 * 1024);
                inflateEnd(&stream);
                if (status != Z_STREAM_END || output.size() > std::size_t{8} * 1024 * 1024) {
                    self->fail();
                    return;
                }
                data = std::move(output);
            }
            if (auto parent = self->owner.lock())
                parent->processMessage(self, data);
            if (!self->finished)
                self->read();
        });
    }
    void enqueue(const json& value) {
        if (finished || !ws.is_open())
            return;
        if (writes.size() >= 128) {
            fail();
            return;
        }
        const bool idle = writes.empty();
        writes.push_back(std::make_shared<std::string>(value.dump()));
        if (idle)
            write();
    }
    void write() {
        auto self = shared_from_this();
        auto data = writes.front();
        ws.text(true);
        ws.async_write(net::buffer(*data), [self, data](beast::error_code ec, std::size_t) {
            if (self->finished)
                return;
            if (ec) {
                self->fail();
                return;
            }
            self->writes.pop_front();
            if (!self->writes.empty())
                self->write();
        });
    }
    void sendHeartbeat(bool trackAck = true) {
        if (auto parent = owner.lock()) {
            if (trackAck)
                ack = false;
            enqueue(
                {{"op", 1}, {"d", parent->sequence_ ? json(*parent->sequence_) : json(nullptr)}});
        }
    }
    void scheduleHeartbeat(uint64_t ms) {
        heartbeat.expires_after(std::chrono::milliseconds(ms));
        auto self = shared_from_this();
        heartbeat.async_wait([self](beast::error_code ec) {
            if (ec || self->finished)
                return;
            if (!self->ack) {
                self->fail();
                return;
            }
            self->sendHeartbeat();
            self->scheduleHeartbeat(self->interval);
        });
    }
};

DiscordWebSocket::DiscordWebSocket(net::io_context& ioc, ssl::context& ctx, std::string token,
                                   DiscordWebSocketOptions options,
                                   std::function<void(DiscordUser)> ready,
                                   std::function<void(std::string)> error)
    : ctx_(ctx), strand_(net::make_strand(ioc)), token_(std::move(token)),
      options_(std::move(options)), onReady_(std::move(ready)), onError_(std::move(error)),
      retryDelay_(options_.reconnectDelay) {
    if (std::count(token_.begin(), token_.end(), '.') < 2)
        throw std::invalid_argument("Invalid token provided");
    if (!options_.connectionTimeout || options_.maxReconnectDelay < options_.reconnectDelay)
        throw std::invalid_argument("Invalid gateway timeout or reconnect delay");
}
DiscordWebSocket::~DiscordWebSocket() = default;

void DiscordWebSocket::connect() {
    net::post(strand_, [self = shared_from_this()] {
        if (self->active_)
            return;
        self->active_ = true;
        self->permanentClose_ = false;
        self->begin();
    });
}
void DiscordWebSocket::begin() {
    if (permanentClose_)
        return;
    connection_ = std::make_shared<Connection>(shared_from_this());
    connection_->start(resumeUrl_.empty() ? options_.gatewayUrl : resumeUrl_,
                       options_.connectionTimeout);
}
void DiscordWebSocket::finish(const std::shared_ptr<Connection>& connection, int code) {
    if (connection->finished)
        return;
    connection->finished = true;
    connection->resolver.cancel();
    connection->deadline.cancel();
    connection->heartbeat.cancel();
    beast::error_code ignored;
    auto& socket = beast::get_lowest_layer(connection->ws).socket();
    // Best-effort teardown: continue closing even when a previous operation failed.
    // NOLINTBEGIN(bugprone-unused-return-value)
    (void)socket.cancel(ignored);
    (void)socket.shutdown(tcp::socket::shutdown_both, ignored);
    (void)socket.close(ignored);
    // NOLINTEND(bugprone-unused-return-value)
    connection->writes.clear();
    if (connection != connection_)
        return;
    if (code == 4007 || code == 4009) {
        sessionId_.clear();
        resumeUrl_.clear();
        sequence_.reset();
    }
    const bool fatal = code == 4004 || code == 4010 || code == 4011 || code == 4012 ||
                       code == 4013 || code == 4014;
    if (permanentClose_ || fatal || (code == 1000 && !options_.alwaysReconnect)) {
        active_ = false;
        if (!permanentClose_ && onError_)
            onError_("Gateway closed with code " + std::to_string(code));
        return;
    }
    if (connection->ready)
        retryDelay_ = options_.reconnectDelay;
    retryTimer_ = std::make_shared<net::steady_timer>(
        strand_, std::chrono::milliseconds(std::max(retryDelay_, connection->retryFloor)));
    retryDelay_ = std::min(options_.maxReconnectDelay, retryDelay_ > options_.maxReconnectDelay / 2
                                                           ? options_.maxReconnectDelay
                                                           : retryDelay_ * 2);
    auto timer = retryTimer_;
    std::weak_ptr<DiscordWebSocket> weak = shared_from_this();
    timer->async_wait([weak, timer](beast::error_code ec) {
        if (auto self = weak.lock(); self && !ec && !self->permanentClose_)
            self->begin();
    });
}
void DiscordWebSocket::processMessage(const std::shared_ptr<Connection>& connection,
                                      const std::string& raw) {
    try {
        auto payload = json::parse(raw);
        if (payload.contains("s") && !payload["s"].is_null())
            sequence_ = payload["s"].get<uint64_t>();
        const auto& data = payload["d"];
        switch (payload.at("op").get<int>()) {
        case 10: {
            connection->interval = data.at("heartbeat_interval").get<uint64_t>();
            if (!connection->interval)
                throw std::invalid_argument("Invalid heartbeat interval");
            thread_local std::mt19937 random(std::random_device{}());
            connection->ack = true;
            connection->scheduleHeartbeat(
                std::uniform_int_distribution<uint64_t>(0, connection->interval - 1)(random));
            if (!sessionId_.empty() && sequence_) {
                sendJson(
                    {{"op", 6},
                     {"d", {{"token", token_}, {"session_id", sessionId_}, {"seq", *sequence_}}}});
            } else {
                json identify;
                to_json(identify, getIdentifyPayload(token_, options_.properties));
                sendJson({{"op", 2}, {"d", identify}});
            }
            break;
        }
        case 0: {
            auto event = payload.value("t", "");
            if (event == "READY") {
                sessionId_ = data.at("session_id");
                resumeUrl_ = data.value("resume_gateway_url", options_.gatewayUrl);
                user_ = DiscordUser::from_json(data.at("user"));
            }
            if (event == "READY" || event == "RESUMED") {
                connection->ready = true;
                connection->deadline.cancel();
                if (presence_)
                    sendJson({{"op", 3}, {"d", *presence_}});
                if (event == "READY" && user_ && onReady_)
                    onReady_(*user_);
            }
            break;
        }
        case 11:
            connection->ack = true;
            break;
        case 1:
            connection->sendHeartbeat(false);
            break;
        case 9: {
            if (!data.get<bool>()) {
                sessionId_.clear();
                resumeUrl_.clear();
                sequence_.reset();
            }
            thread_local std::mt19937 random(std::random_device{}());
            connection->retryFloor = std::uniform_int_distribution<uint64_t>(1000, 5000)(random);
            finish(connection, 4000);
            break;
        }
        case 7:
            finish(connection, 4000);
            break;
        default:
            break;
        }
    } catch (const std::exception& error) {
        utils::logger::warn("Invalid gateway message: " + std::string(error.what()));
        finish(connection, 1006);
    }
}
void DiscordWebSocket::sendJson(const json& value) {
    if (connection_)
        connection_->enqueue(value);
}
void DiscordWebSocket::sendActivity(PresenceUpdatePayload presence) {
    net::post(strand_, [self = shared_from_this(), presence = std::move(presence)] {
        self->presence_ = json(presence);
        if (self->connection_ && self->connection_->ready)
            self->sendJson({{"op", 3}, {"d", *self->presence_}});
    });
}
void DiscordWebSocket::close(bool force) {
    net::post(strand_, [self = shared_from_this(), force] {
        self->permanentClose_ = force || !self->options_.alwaysReconnect;
        if (self->permanentClose_ && self->retryTimer_)
            self->retryTimer_->cancel();
        if (self->connection_)
            self->finish(self->connection_, 1000);
        if (self->permanentClose_)
            self->active_ = false;
    });
}
} // namespace hieuxyz::gateway

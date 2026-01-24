#include "DiscordWebSocket.hpp"
#include "../utils/logger.hpp"
#include <iostream>
#include <boost/asio/connect.hpp> 

namespace hieuxyz::gateway {

using namespace entities;

DiscordWebSocket::DiscordWebSocket(net::io_context& ioc, ssl::context& ctx, std::string t, DiscordWebSocketOptions opt, std::function<void(DiscordUser)> onReady)
    : ioc_(ioc), ctx_(ctx), strand_(net::make_strand(ioc)), resolver_(strand_), token_(std::move(t)), options_(opt), onReadyCallback_(onReady) {
    zlibBuffer_.resize(1024 * 16);
    zstream_.zalloc = Z_NULL;
    zstream_.zfree = Z_NULL;
    zstream_.opaque = Z_NULL;
}

DiscordWebSocket::~DiscordWebSocket() {
    if (zlibInitialized_) inflateEnd(&zstream_);
}

void DiscordWebSocket::connect() {
    if (isReconnecting_) return;
    isReconnecting_ = true;
    std::string host = "gateway.discord.gg";
    if (!resumeUrl_.empty()) {
        auto pos = resumeUrl_.find("wss://");
        if (pos != std::string::npos) host = resumeUrl_.substr(6);
        auto slash = host.find('/');
        if (slash != std::string::npos) host = host.substr(0, slash);
    }
    utils::logger::info("Connecting to " + host + "...");
    if (zlibInitialized_) {
        inflateEnd(&zstream_);
        zlibInitialized_ = false;
    }
    zstream_.zalloc = Z_NULL;
    zstream_.zfree = Z_NULL;
    zstream_.opaque = Z_NULL;
    zstream_.next_in = Z_NULL;
    zstream_.avail_in = 0;
    ws_ = std::make_unique<websocket::stream<beast::ssl_stream<beast::tcp_stream>>>(ioc_, ctx_);
    lastHeartbeatAck_ = true;
    resolver_.async_resolve(host, "443", beast::bind_front_handler(&DiscordWebSocket::on_resolve, shared_from_this()));
}

void DiscordWebSocket::on_resolve(beast::error_code ec, tcp::resolver::results_type results) {
    if (ec) {
        utils::logger::error("Resolve failed: " + ec.message());
        isReconnecting_ = false;
        return;
    }
    beast::get_lowest_layer(*ws_).expires_after(std::chrono::seconds(30));
    beast::get_lowest_layer(*ws_).async_connect(results, beast::bind_front_handler(&DiscordWebSocket::on_connect, shared_from_this()));
}

void DiscordWebSocket::on_connect(beast::error_code ec, tcp::resolver::results_type::endpoint_type) {
    if (ec) {
        utils::logger::error("Connect failed: " + ec.message());
        isReconnecting_ = false;
        return;
    }
    beast::get_lowest_layer(*ws_).expires_never();
    if (!SSL_set_tlsext_host_name(ws_->next_layer().native_handle(), "gateway.discord.gg")) {
        utils::logger::error("SSL SNI failed");
        return;
    }
    ws_->next_layer().async_handshake(ssl::stream_base::client, beast::bind_front_handler(&DiscordWebSocket::on_ssl_handshake, shared_from_this()));
}

void DiscordWebSocket::on_ssl_handshake(beast::error_code ec) {
    if (ec) {
        utils::logger::error("SSL Handshake failed: " + ec.message());
        isReconnecting_ = false;
        close();
        return;
    }
    
    std::string host = "gateway.discord.gg"; 
    std::string path = "/?v=10&encoding=json&compress=zlib-stream";
    
    ws_->async_handshake(host, path, beast::bind_front_handler(&DiscordWebSocket::on_handshake, shared_from_this()));
}

void DiscordWebSocket::on_handshake(beast::error_code ec) {
    if (ec) {
        utils::logger::error("WS Handshake failed: " + ec.message());
        isReconnecting_ = false;
        close();
        return;
    }
    
    utils::logger::info("Connected to Gateway.");
    isReconnecting_ = false;
    ws_->async_read(buffer_, beast::bind_front_handler(&DiscordWebSocket::on_read, shared_from_this()));
}

void DiscordWebSocket::on_read(beast::error_code ec, std::size_t bytes_transferred) {
    if (ec) {
        if(ec == websocket::error::closed) {
             on_close(ec);
        } else {
             if (ec != net::error::operation_aborted)
                utils::logger::error("Read failed: " + ec.message());
             close();
        }
        return;
    }

    std::string data = beast::buffers_to_string(buffer_.data());
    
    if (ws_->got_binary()) {
        std::string decompressed = decompress(data.c_str(), data.size());
        if(!decompressed.empty()) processMessage(decompressed);
    } else {
        processMessage(data);
    }

    buffer_.consume(buffer_.size());
    ws_->async_read(buffer_, beast::bind_front_handler(&DiscordWebSocket::on_read, shared_from_this()));
}

std::string DiscordWebSocket::decompress(const char* data, size_t len) {
    if (!zlibInitialized_) {
        inflateInit(&zstream_);
        zlibInitialized_ = true;
    }

    zstream_.next_in = (Bytef*)data;
    zstream_.avail_in = len;
    
    std::string out;
    
    do {
        zstream_.next_out = (Bytef*)zlibBuffer_.data();
        zstream_.avail_out = zlibBuffer_.size();
        
        int ret = inflate(&zstream_, Z_NO_FLUSH);
        if (ret == Z_OK || ret == Z_STREAM_END) {
             out.append(zlibBuffer_.data(), zlibBuffer_.size() - zstream_.avail_out);
        } else {
             utils::logger::error("ZLib inflate error: " + std::to_string(ret));
             return "";
        }
    } while (zstream_.avail_out == 0);

    return out;
}

void DiscordWebSocket::processMessage(const std::string& msg) {
    try {
        auto j = json::parse(msg);
        GatewayPayload payload;
        payload.op = static_cast<OpCode>(j["op"].get<int>());
        payload.d = j["d"];
        if(j.contains("s") && !j["s"].is_null()) payload.s = j["s"].get<uint64_t>();
        if(j.contains("t") && !j["t"].is_null()) payload.t = j["t"].get<std::string>();

        if(payload.s) sequence_ = *payload.s;

        switch(payload.op) {
            case OpCode::HELLO: {
                heartbeatIntervalMs_ = payload.d["heartbeat_interval"];
                utils::logger::info("Hello received. Interval: " + std::to_string(heartbeatIntervalMs_) + "ms.");
                startHeartbeat(heartbeatIntervalMs_);
                if(!sessionId_.empty()) resume();
                else identify();
                break;
            }
            case OpCode::DISPATCH: {
                if(payload.t == "READY") {
                    sessionId_ = payload.d["session_id"];
                    resumeUrl_ = payload.d["resume_gateway_url"];
                    utils::logger::info("Session READY. Session ID: " + sessionId_ + ". Resume URL set.");
                    auto user = DiscordUser::from_json(payload.d["user"]);
                    onReadyCallback_(user);
                } else if (payload.t == "RESUMED") {
                    utils::logger::info("The session has been successfully resumed.");
                }
                break;
            }
            case OpCode::HEARTBEAT_ACK:
                utils::logger::info("Heartbeat acknowledged.");
                lastHeartbeatAck_ = true;
                break;
            case OpCode::HEARTBEAT:
                sendHeartbeat();
                break;
            case OpCode::RECONNECT:
                utils::logger::info("Gateway requested RECONNECT. Closing to reconnect and resume.");
                close();
                break;
            case OpCode::INVALID_SESSION: {
                bool resumable = payload.d.get<bool>();
                utils::logger::warn("Received INVALID_SESSION. Resumable: " + std::to_string(resumable));
                if(!resumable) {
                    sessionId_ = "";
                    sequence_ = std::nullopt;
                }
                close(); 
                break;
            }
            default: break;
        }
    } catch(std::exception& e) {
        utils::logger::error("Parse Error: " + std::string(e.what()));
    }
}

void DiscordWebSocket::startHeartbeat(uint64_t interval) {
    heartbeating_ = true;
    lastHeartbeatAck_ = true;
    heartbeatTimer_ = std::make_shared<net::steady_timer>(ioc_, std::chrono::milliseconds(interval));
    heartbeatTimer_->async_wait(beast::bind_front_handler(&DiscordWebSocket::on_heartbeat, shared_from_this()));
}

void DiscordWebSocket::on_heartbeat(beast::error_code ec) {
    if(ec == net::error::operation_aborted || !heartbeating_) return;
    
    if(!lastHeartbeatAck_) {
        utils::logger::warn("Heartbeat ACK missing. Connection is zombie. Terminating to resume...");
        if (ws_) ws_->async_close(websocket::close_code::normal, beast::bind_front_handler(&DiscordWebSocket::on_close, shared_from_this()));
        return;
    }
    
    lastHeartbeatAck_ = false;
    sendHeartbeat();
    
    heartbeatTimer_->expires_at(heartbeatTimer_->expiry() + std::chrono::milliseconds(heartbeatIntervalMs_));
    heartbeatTimer_->async_wait(beast::bind_front_handler(&DiscordWebSocket::on_heartbeat, shared_from_this()));
}

void DiscordWebSocket::sendHeartbeat() {
    json j;
    j["op"] = 1;
    std::string seqStr = "null";
    if(sequence_) {
        j["d"] = *sequence_;
        seqStr = std::to_string(*sequence_);
    } else {
        j["d"] = nullptr;
    }
    utils::logger::info("Heartbeat sent with sequence " + seqStr + ".");
    sendJson(j);
}

void DiscordWebSocket::identify() {
    auto payload = getIdentifyPayload(token_, options_.properties);
    json j;
    to_json(j, payload);
    sendJson({{"op", 2}, {"d", j}});
    utils::logger::info("Identify payload sent.");
}

void DiscordWebSocket::resume() {
    json j = {
        {"op", 6},
        {"d", {
            {"token", token_},
            {"session_id", sessionId_},
            {"seq", sequence_ ? *sequence_ : 0}
        }}
    };
    sendJson(j);
    utils::logger::info("Resume payload sent.");
}

void DiscordWebSocket::sendActivity(PresenceUpdatePayload presence) {
    json pj;
    to_json(pj, presence);
    json j = {
        {"op", 3},
        {"d", pj}
    };
    sendJson(j);
    utils::logger::info("Presence update sent.");
}

void DiscordWebSocket::sendJson(const nlohmann::json& j) {
    auto str = std::make_shared<std::string>(j.dump());
    net::post(strand_, [this, str](){
        if(ws_) ws_->async_write(net::buffer(*str), [](beast::error_code, std::size_t){});
    });
}

void DiscordWebSocket::close(bool force) {
    if(force) {
        utils::logger::info("Forcing permanent closure.");
        permanentClose_ = true;
    } else {
        utils::logger::info("Closing connection manually...");
    }
    heartbeating_ = false;
    if(heartbeatTimer_) heartbeatTimer_->cancel();
    if(ws_) {
        ws_->async_close(websocket::close_code::normal, beast::bind_front_handler(&DiscordWebSocket::on_close, shared_from_this()));
    } else {
        on_close(net::error::connection_aborted);
    }
}

void DiscordWebSocket::on_close(beast::error_code ec) {
    if (ec != net::error::operation_aborted)
        utils::logger::warn("Connection closed.");
        
    heartbeating_ = false;
    if(heartbeatTimer_) heartbeatTimer_->cancel();
    
    if(!permanentClose_ && (options_.alwaysReconnect || shouldReconnect(ws_ ? ws_->reason().code : 1000))) {
        utils::logger::info("Attempting to reconnect in 5 seconds...");
        auto timer = std::make_shared<net::steady_timer>(ioc_, std::chrono::seconds(5));
        timer->async_wait([this, timer](beast::error_code){
            connect();
        });
    } else {
        if (!options_.alwaysReconnect)
            utils::logger::info("Not attempting to reconnect based on client options.");
    }
}

bool DiscordWebSocket::shouldReconnect(int code) {
    const std::vector<int> fatal = {4004, 4010, 4011, 4013, 4014};
    for(int f : fatal) if(f == code) {
        utils::logger::error("Fatal WebSocket error received (code: " + std::to_string(code) + "). Will not reconnect.");
        return false;
    }
    return true;
}

}
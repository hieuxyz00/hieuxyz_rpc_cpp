#include "../src/hieuxyz/Client.hpp"
#include "../src/hieuxyz/utils/logger.hpp"
#include <boost/asio.hpp>
#include <cstdlib>
#include <iostream>

using namespace hieuxyz;
using namespace hieuxyz::rpc;

int main() try {
    const char* token_env = std::getenv("DISCORD_USER_TOKEN");
    if (!token_env) {
        utils::logger::error("DISCORD_USER_TOKEN not set.");
        return 1;
    }
    boost::asio::io_context main_ioc;
    auto client = Client::create({.token = token_env, .alwaysReconnect = true});
    client->run();
    uint64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::system_clock::now().time_since_epoch())
                       .count();
    client->rpc->setName("Visual Studio Code")
        .setDetails("Editing Client.cpp")
        .setState("Workspace: hieuxyz_rpc_cpp")
        .setPlatform("desktop")
        .setType(0)
        .setStatus("dnd")
        .setTimestamps(now, std::nullopt)
        .setApplicationId("383226320970055681")
        .setLargeImage("cpp", "C++")
        .setSmallImage("vscode", "VS Code")
        .setButtons({{"View on GitHub", "https://github.com/hieuxyz00/hieuxyz_rpc_cpp"},
                     {"Github Profile", "https://github.com/hieuxyz00"}})
        .build();

    utils::logger::info("RPC Updated. Multi-RPC test in 15 seconds...");
    auto timer = std::make_shared<boost::asio::steady_timer>(main_ioc, std::chrono::seconds(15));

    timer->async_wait([client](const boost::system::error_code& ec) {
        if (!ec) {
            utils::logger::info("Creating second RPC...");
            auto musicRpc = client->createRPC();
            musicRpc->setName("Spotify")
                .setDetails("Listening to Lo-Fi")
                .setType(2)
                .setApplicationId("12345678901234567")
                .build();
        }
    });
    boost::asio::signal_set signals(main_ioc, SIGINT, SIGTERM);
    signals.async_wait([&](const boost::system::error_code&, int signal_number) {
        utils::logger::info("Signal received (" + std::to_string(signal_number) + "). Closing...");
        timer->cancel();
        client->close(true);
        main_ioc.stop();
    });
    main_ioc.run();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

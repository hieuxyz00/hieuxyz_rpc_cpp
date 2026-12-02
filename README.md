# hieuxyz_rpc

> A powerful Discord Rich Presence library for C++ (C++20).
> **Note:** This project is a C++ port of the TypeScript library [@hieuxyz/rpc](https://github.com/hieuxyz00/hieuxyz_rpc).

[![License](https://img.shields.io/badge/license-ISC-blue.svg)](LICENSE)
[![Standard](https://img.shields.io/badge/c%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)

`hieuxyz_rpc` allows you to control the RPC status of a Discord **User Account** directly from C++. It leverages Boost.Asio and Boost.Beast for asynchronous networking.

> [!WARNING]
> **I do not take responsibility for any blocked Discord accounts resulting from the use of this library.**

> [!CAUTION]
> **Using this on a User Account is against the [Discord Terms of Service](https://discord.com/terms) (Self-botting) and may lead to account termination.**
> **By using this library, you accept the risk involved in exposing your Discord Token.**

## Requirements

See [API reference](docs/api.md) for options and connection behavior.

- **C++20 Compiler** (GCC, Clang, MSVC)
- **CMake 3.20+**
- **Dependencies** (Must be installed on system):
  - Boost (Asio and Beast headers; Boost.URL is not required)
  - OpenSSL
  - ZLib
  - LibCurl
  - Threads
- **Bundled Dependencies** (Included in this repo):
  - nlohmann/json

## Installation

The best way to use this library is via CMake's `FetchContent`.

Add this to your `CMakeLists.txt`:

```cmake
include(FetchContent)

FetchContent_Declare(
    hieuxyz_rpc
    GIT_REPOSITORY https://github.com/hieuxyz00/hieuxyz_rpc_cpp.git
    GIT_TAG main
)
FetchContent_MakeAvailable(hieuxyz_rpc)

# ... inside your target definition
target_link_libraries(your_project_name PRIVATE hieuxyz_rpc)
```

You can build and install this library globally or to a local directory.

### 1. Build and Install

```bash
# Clone the repository
git clone https://github.com/hieuxyz00/hieuxyz_rpc_cpp.git hieuxyz_rpc
cd hieuxyz_rpc

# Build
mkdir build && cd build
cmake .. 
cmake --build .

# Install (Requires sudo if installing to /usr/local)
sudo cmake --install .
```

*Note: If you want to install to a specific folder (e.g. `./dist`), use `-DCMAKE_INSTALL_PREFIX=../dist` during configuration.*

Once installed, you can easily use it in your CMake project.

**CMakeLists.txt**:

```cmake
cmake_minimum_required(VERSION 3.20)
project(MyRPC)

find_package(hieuxyz_rpc REQUIRED)

add_executable(rpc main.cpp)
target_link_libraries(rpc PRIVATE hieuxyz_rpc::hieuxyz_rpc)
```

## Building Examples

The examples are disabled by default when included as a library, but you can enable them when building from source:

```bash
cmake .. -DHIEUXYZ_BUILD_EXAMPLES=ON
cmake --build .
./example_main
```

## Usage

### Basic Example

**main.cpp**:
```cpp
#include <hieuxyz/Client.hpp>
#include <hieuxyz/utils/logger.hpp>
#include <boost/asio.hpp>
#include <iostream>

using namespace hieuxyz;

int main() {
    // Initialize Context
    boost::asio::io_context ioc;
    
    // Create Client
    auto client = Client::create({
        .token = "YOUR_DISCORD_USER_TOKEN",
        .alwaysReconnect = true
    });

    // Connect and block until READY (network IO runs on an internal thread)
    client->run();

    // Update Presence
    uint64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    // Note: Use arrow syntax -> as client and rpc are shared_ptr
    client->rpc->setName("Visual Studio Code")
          .setDetails("Writing C++ code")
          .setState("Workspace: hieuxyz_cpp")
          .setPlatform("desktop") // desktop, android, xbox, etc.
          .setType(0) // 0: Playing
          .setApplicationId("383226320970055681")
          .setStatus("dnd")
          .setTimestamps(now, std::nullopt)
          .setLargeImage("cpp", "C++")
          .setButtons({
              {"View Repo", "https://github.com/hieuxyz00/hieuxyz_rpc_cpp"}
          })
          .build();

    // Keep alive or handle signals
    boost::asio::signal_set signals(ioc, SIGINT, SIGTERM);
    signals.async_wait([&](const boost::system::error_code&, int){
        client->close(true);
        ioc.stop();
    });
    
    ioc.run();
    return 0;
}
```

## Advanced Usage

### Client Spoofing

You can spoof the client properties to appear as a different device (e.g., Smartphone, Console).

```cpp
auto client = Client::create({
    .token = "YOUR_TOKEN",
    .properties = hieuxyz::gateway::entities::ClientProperties{
        .os = "Android",
        .browser = "Discord Android",
        .device = "Android16"
    }
});
```

### Multi-RPC

Display multiple statuses simultaneously.

```cpp
// Update Default RPC
client->rpc->setName("Coding C++").build();

// Create Second RPC
auto musicRpc = client->createRPC();
musicRpc->setName("Spotify")
        .setDetails("Listening to Lo-Fi")
        .setType(2) // Listening
        .setApplicationId("12345678901234567") // Must be a different ID than the other RPC
        .build();

// To remove:
// client->removeRPC(musicRpc);
```

## API Reference

### Class `Client`

- `Client::create(ClientOptions)`: Creates a `std::shared_ptr<Client>`.
- `client->run()`: Blocks until READY, or throws on a terminal initial error.
- `client->close(bool force)`: Closes connection.
- `client->rpc`: Access the default `HieuxyzRPC` builder.
- `client->createRPC()`: Creates a new `HieuxyzRPC` instance.
- `client->removeRPC(instance)`: Removes and destroys one builder.

### Class `HieuxyzRPC`

Builder class for Rich Presence. Methods are chainable.

- `.setName(string)`: Activity name.
- `.setDetails(string)`: Activity details.
- `.setState(string)`: Activity state.
- `.setType(int | ActivityType | string)`: playing, streaming, listening, watching, custom, competing (0–5).
- `.setTimestamps(start, end)`: Unix timestamps in ms.
- `.setParty(current, max, id)`: Set party size and ID.
- `.setLargeImage(source, text)`: `source` can be a URL, Asset Key, or `RpcImage`.
- `.setSmallImage(source, text)`: Same as above.
- `.setButtons(vector<pair<string, string>>)`: List of {Label, URL}.
- `.setApplicationId(string)`: Custom App ID.
- `.setFlags(uint32_t)`: Set flags (e.g. `ActivityFlags::INSTANCE`).
- `.setSecrets(join, spectate, match)`: Set secrets for game invites.
- `.setSyncId(string)`: Set Sync ID (Spotify).
- `.setInstance(bool)`: Mark as game instance.

- `.clearDetails()`, `.clearState()`, `.clearTimestamps()`, `.clearParty()`, `.clearButtons()`, `.clearSecrets()`, `.clearInstance()`, `.clearLargeImage()`, `.clearSmallImage()`.

- `.build()` / `.updateRPC()`: Sends the payload to Discord.
- `.clear()`: Resets the entire RPC state.

## Building the Project

```bash
mkdir build
cd build
cmake ..
cmake --build .
```

## Author

- Developed by **hieuxyz**
- GitHub: [@hieuxyz00](https://github.com/hieuxyz00)

## License

ISC License

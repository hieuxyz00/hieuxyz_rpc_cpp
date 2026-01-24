#pragma once
#include <iostream>
#include <string>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <syncstream>

namespace hieuxyz::utils {

class logger {
private:
    static std::string get_timestamp() {
        auto now = std::chrono::system_clock::now();
        auto in_time_t = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << std::put_time(std::localtime(&in_time_t), "%Y-%m-%dT%H:%M:%S");
        return ss.str();
    }

public:
    static void info(const std::string& message) {
        std::osyncstream(std::cout) << "[INFO] " << get_timestamp() << " - " << message << std::endl;
    }
    static void warn(const std::string& message) {
        std::osyncstream(std::cerr) << "[WARN] " << get_timestamp() << " - " << message << std::endl;
    }
    static void error(const std::string& message) {
        std::osyncstream(std::cerr) << "[ERROR] " << get_timestamp() << " - " << message << std::endl;
    }
};

}
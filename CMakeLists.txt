cmake_minimum_required(VERSION 3.20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(POLICY CMP0167)
    cmake_policy(SET CMP0167 OLD)
endif()
if(POLICY CMP0144)
    cmake_policy(SET CMP0144 NEW)
endif()

project(hieuxyz_rpc VERSION 0.0.2 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    option(HIEUXYZ_BUILD_EXAMPLES "Build example applications" ON)
else()
    option(HIEUXYZ_BUILD_EXAMPLES "Build example applications" OFF)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(Boost_NO_BOOST_CMAKE ON)

find_package(Boost REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

add_library(${PROJECT_NAME}
    src/hieuxyz/Client.cpp
    src/hieuxyz/gateway/DiscordWebSocket.cpp
    src/hieuxyz/rpc/HieuxyzRPC.cpp
    src/hieuxyz/rpc/ImageService.cpp
    src/hieuxyz/rpc/RpcImage.cpp
)

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_20)
option(HIEUXYZ_ENABLE_SANITIZERS "Enable address and undefined behavior sanitizers" OFF)
if(HIEUXYZ_ENABLE_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${PROJECT_NAME} PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${PROJECT_NAME} PUBLIC -fsanitize=address,undefined)
endif()
option(HIEUXYZ_WARNINGS_AS_ERRORS "Treat library compiler warnings as errors" ON)
if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /permissive-)
    if(HIEUXYZ_WARNINGS_AS_ERRORS)
        target_compile_options(${PROJECT_NAME} PRIVATE /WX)
    endif()
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic -Wswitch-enum)
    if(HIEUXYZ_WARNINGS_AS_ERRORS)
        target_compile_options(${PROJECT_NAME} PRIVATE -Werror)
    endif()
endif()

target_compile_definitions(${PROJECT_NAME} PUBLIC
    BOOST_ASIO_HEADER_ONLY
    BOOST_ERROR_CODE_HEADER_ONLY
)

target_include_directories(${PROJECT_NAME} PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/third_party> 
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    ${Boost_INCLUDE_DIRS}
    ${OPENSSL_INCLUDE_DIR}
    ${ZLIB_INCLUDE_DIRS}
    ${CURL_INCLUDE_DIRS}
)

if(TARGET Boost::headers)
    target_link_libraries(${PROJECT_NAME} PUBLIC Boost::headers)
else()
    target_include_directories(${PROJECT_NAME} PUBLIC ${Boost_INCLUDE_DIRS})
endif()

target_link_libraries(${PROJECT_NAME} PUBLIC
    OpenSSL::SSL
    OpenSSL::Crypto
    ZLIB::ZLIB
    CURL::libcurl
    Threads::Threads
)

install(TARGETS ${PROJECT_NAME}
    EXPORT hieuxyz_rpcTargets
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY src/hieuxyz
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "*.hpp"
)

install(DIRECTORY third_party/nlohmann
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/hieuxyz_rpcConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/hieuxyz_rpcConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/hieuxyz_rpcConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hieuxyz_rpc
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/hieuxyz_rpcConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/hieuxyz_rpcConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hieuxyz_rpc
)

install(EXPORT hieuxyz_rpcTargets
    FILE hieuxyz_rpcTargets.cmake
    NAMESPACE hieuxyz_rpc::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/hieuxyz_rpc
)

if(HIEUXYZ_BUILD_EXAMPLES)
    add_executable(example_main examples/main.cpp)
    find_library(JEMALLOC_LIB jemalloc)
    if(JEMALLOC_LIB)
        target_link_libraries(example_main PRIVATE ${JEMALLOC_LIB})
        target_compile_definitions(example_main PRIVATE USE_JEMALLOC)
    endif()
    target_link_libraries(example_main PRIVATE ${PROJECT_NAME})
endif()

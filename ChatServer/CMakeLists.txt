cmake_minimum_required(VERSION 3.10)
project(AIChatServer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Debug)

add_executable(AIChatServer main.cpp ChatServer.cpp)
set(EXECUTABLE_OUTPUT_PATH ${CMAKE_BINARY_DIR})

find_package(OpenSSL REQUIRED)
target_compile_definitions(AIChatServer PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)

link_directories(/usr/local/lib)

target_link_libraries(AIChatServer
    ai_chat_sdk
    jsoncpp
    fmt
    spdlog
    gflags
    OpenSSL::SSL
    OpenSSL::Crypto
    sqlite3
)

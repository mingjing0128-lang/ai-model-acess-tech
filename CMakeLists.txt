cmake_minimum_required(VERSION 3.10)
project(AIModelAcessTech)

# 设置C++标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_BUILD_TYPE Debug)

# 子目录
add_subdirectory(sdk)
add_subdirectory(ChatServer)
add_subdirectory(test)

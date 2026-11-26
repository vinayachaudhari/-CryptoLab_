cmake_minimum_required(VERSION 3.10)
project(CryptoLab CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_library(cryptocore STATIC
    src/sha256.cpp src/dh.cpp src/aes.cpp src/des.cpp src/api.cpp)
target_include_directories(cryptocore PUBLIC src)

# Command-line tool
add_executable(cryptolab src/cli.cpp)
target_link_libraries(cryptolab cryptocore)

# Web server (no external libraries)
add_executable(cryptolab_server src/server.cpp src/http.cpp src/store.cpp src/chat.cpp)
target_link_libraries(cryptolab_server cryptocore Threads::Threads)
if(WIN32)
  target_link_libraries(cryptolab_server ws2_32)
endif()

enable_testing()
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core cryptocore)
add_test(NAME core COMMAND test_core)

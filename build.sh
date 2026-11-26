#!/bin/sh
# Linux / macOS build (or use CMake). Run ./run.sh afterwards.
set -e
SRC="src/sha256.cpp src/dh.cpp src/aes.cpp src/des.cpp src/api.cpp"
g++ -std=c++17 -O2 -pthread $SRC src/store.cpp src/chat.cpp src/http.cpp src/server.cpp -o cryptolab_server
g++ -std=c++17 -O2 $SRC tests/test_core.cpp -o test_core
g++ -std=c++17 -O2 $SRC src/cli.cpp -o cryptolab
echo "Build OK. Run ./test_core to self-check, then ./run.sh"

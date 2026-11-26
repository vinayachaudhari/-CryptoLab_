@echo off
REM Build CryptoLab on Windows with MinGW-w64 g++ (e.g. MSYS2 UCRT64: pacman -S mingw-w64-ucrt-x86_64-gcc)
set SRC=src\sha256.cpp src\dh.cpp src\aes.cpp src\des.cpp src\api.cpp
g++ -std=c++17 -O2 -pthread %SRC% src\store.cpp src\chat.cpp src\http.cpp src\server.cpp -o cryptolab_server.exe -lws2_32 || goto :err
g++ -std=c++17 -O2 %SRC% tests\test_core.cpp -o test_core.exe || goto :err
g++ -std=c++17 -O2 %SRC% src\cli.cpp -o cryptolab.exe || goto :err
echo.
echo Build OK. Run test_core.exe to self-check, then run.bat to start the simulator.
exit /b 0
:err
echo Build failed.
exit /b 1

@echo off
setlocal
if not exist build mkdir build

echo Building Checkers C++ (GUI)...
g++ -std=c++17 -O2 -Wall -Wextra -Isrc src\CheckersEngine.cpp src\AI.cpp src\WinGui.cpp -o build\checkers.exe -mwindows -static -lgdiplus -lgdi32 -luser32
if errorlevel 1 exit /b 1

echo Building Unit Tests...
g++ -std=c++17 -O2 -Wall -Wextra -Isrc src\CheckersEngine.cpp src\AI.cpp tests\test_engine.cpp -o build\test_engine.exe -static
if errorlevel 1 exit /b 1

echo Running Unit Tests...
build\test_engine.exe
if errorlevel 1 exit /b 1

echo.
echo Build successful! Run build\checkers.exe to play.

@echo off
echo Compiling WACDS C++ Discrete-Event Simulator...
g++ -std=c++17 -O3 -Iinclude src/workload.cpp src/baseline_scheduler.cpp src/wacds_scheduler.cpp src/simulator.cpp src/wacds_engine.cpp src/main.cpp -o wacds_sim.exe
if %ERRORLEVEL% equ 0 (
    echo Compilation successful: wacds_sim.exe
) else (
    echo Compilation failed with error code %ERRORLEVEL%
)

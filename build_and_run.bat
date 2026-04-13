@echo off
if exist build rmdir /s /q build
mkdir build
cd build
cmake ..
cmake --build . --config Release
if %errorlevel% == 0 (
    Release\fluid_sim.exe
) else (
    echo Build failed.
    pause
)

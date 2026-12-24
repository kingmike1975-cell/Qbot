@echo off
rem Builds Qbot on Windows. Needs Visual Studio with "Desktop development with C++" and CMake.
cd /d "%~dp0"
cmake -S . -B build -A x64 || exit /b 1
cmake --build build --config Release --target Qbot_VST3 --parallel || exit /b 1
echo Copy the folder build\Qbot_artefacts\Release\VST3\Qbot.vst3 to C:\Program Files\Common Files\VST3

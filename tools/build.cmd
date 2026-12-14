@echo off
setlocal
call "D:\VS\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set PATH=D:\VS\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;D:\VS\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%
cd /d "%~dp0..\win"
if not exist build cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -S . -B build
cmake --build build

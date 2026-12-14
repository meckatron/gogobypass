@echo off
rem build only the asInvoker twin (no collision with a running elevated instance)
setlocal
call "D:\VS\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set PATH=D:\VS\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;D:\VS\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%
cd /d "%~dp0..\win"
cmake --build build --target ldb-bypass-user

@echo off
rem fast incremental build: no vcvars, explicit toolchain paths so it finishes in ~2 s
set "MSVC=D:\VS\BuildTools\VC\Tools\MSVC\14.44.35207"
set "KIT=C:\Program Files (x86)\Windows Kits\10"
set "KITV=10.0.26100.0"
set "PATH=%MSVC%\bin\Hostx64\x64;%KIT%\bin\%KITV%\x64;%PATH%"
set "INCLUDE=%MSVC%\include;%KIT%\Include\%KITV%\ucrt;%KIT%\Include\%KITV%\shared;%KIT%\Include\%KITV%\um"
set "LIB=%MSVC%\lib\x64;%KIT%\Lib\%KITV%\ucrt\x64;%KIT%\Lib\%KITV%\um\x64"
cd /d "%~dp0..\win"
D:\VS\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe --build build

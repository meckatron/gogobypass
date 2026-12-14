@echo off
set "MSVC=D:\VS\BuildTools\VC\Tools\MSVC\14.44.35207"
set "KIT=C:\Program Files (x86)\Windows Kits\10"
set "KITV=10.0.26100.0"
set "PATH=%MSVC%\bin\Hostx64\x64;%KIT%\bin\%KITV%\x64;%PATH%"
set "INCLUDE=%MSVC%\include;%KIT%\Include\%KITV%\ucrt;%KIT%\Include\%KITV%\shared;%KIT%\Include\%KITV%\um"
cd /d "%~dp0..\win\src"
cl /nologo /P /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_WIN32_WINNT=0x0A00 /Fi"%TEMP%\grab.i" grab.cpp > "%TEMP%\pre.log" 2>&1
echo exit=%errorlevel% >> "%TEMP%\pre.log"

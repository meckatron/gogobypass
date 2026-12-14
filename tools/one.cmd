@echo off
setlocal
set "TGT=%~2"
if "%TGT%"=="" set "TGT=ldb-bypass"
set "MSVC=D:\VS\BuildTools\VC\Tools\MSVC\14.44.35207"
set "KIT=C:\Program Files (x86)\Windows Kits\10"
set "KITV=10.0.26100.0"
set "PATH=%MSVC%\bin\Hostx64\x64;%KIT%\bin\%KITV%\x64;%PATH%"
set "INCLUDE=%MSVC%\include;%KIT%\Include\%KITV%\ucrt;%KIT%\Include\%KITV%\shared;%KIT%\Include\%KITV%\um"
set "LIB=%MSVC%\lib\x64;%KIT%\Lib\%KITV%\ucrt\x64;%KIT%\Lib\%KITV%\um\x64"
cd /d "%~dp0..\win\build"
set "LOG=%TEMP%\one.log"
set "DEFS=/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_WIN32_WINNT=0x0A00"
set "OPTS=/nologo /c /W4 /permissive- /guard:cf /EHsc /std:c++20 /O2 /MT /Fo"
echo one %1 %TGT% >> "%LOG%"
cl %DEFS% %OPTS%CMakeFiles\%TGT%.dir\src\%1.cpp.obj ..\src\%1.cpp >> "%LOG%" 2>&1
echo exit=%errorlevel% >> "%LOG%"

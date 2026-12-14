@echo off
rem rc + link one target: link1.cmd [ldb-bypass|ldb-bypass-user]
setlocal
set "TGT=%~1"
if "%TGT%"=="" set "TGT=ldb-bypass"
set "MSVC=D:\VS\BuildTools\VC\Tools\MSVC\14.44.35207"
set "KIT=C:\Program Files (x86)\Windows Kits\10"
set "KITV=10.0.26100.0"
set "PATH=%MSVC%\bin\Hostx64\x64;%KIT%\bin\%KITV%\x64;%PATH%"
set "INCLUDE=%MSVC%\include;%KIT%\Include\%KITV%\ucrt;%KIT%\Include\%KITV%\shared;%KIT%\Include\%KITV%\um"
set "LIB=%MSVC%\lib\x64;%KIT%\Lib\%KITV%\ucrt\x64;%KIT%\Lib\%KITV%\um\x64"
cd /d "%~dp0..\win\build"
set "LIBS=user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib shlwapi.lib psapi.lib dwmapi.lib version.lib windowscodecs.lib bcrypt.lib uxtheme.lib advapi32.lib UIAutomationCore.lib kernel32.lib uuid.lib comdlg32.lib"
rc /nologo /fo CMakeFiles\%TGT%.dir\app.rc.res ..\app.rc || exit /b 1
link /nologo /OUT:%TGT%.exe /INCREMENTAL:NO /SUBSYSTEM:WINDOWS /GUARD:CF /DYNAMICBASE /HIGHENTROPYVA /MANIFEST:NO ^
  CMakeFiles\%TGT%.dir\src\*.obj CMakeFiles\%TGT%.dir\app.rc.res %LIBS% || exit /b 1
echo LINKED %TGT%

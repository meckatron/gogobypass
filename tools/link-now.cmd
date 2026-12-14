@echo off
if /i "%~1"=="_run" goto run
rem re-exec ourselves in a detached minimised window with output to a log (the agent shell dies fast)
start "" /min cmd /c ""%~f0" _run > "%~dp0..\win\build\link.log" 2>&1"
exit /b

:run
rem direct compile of the touched files + link, no ninja/CMake regeneration step
set "MSVC=D:\VS\BuildTools\VC\Tools\MSVC\14.44.35207"
set "KIT=C:\Program Files (x86)\Windows Kits\10"
set "KITV=10.0.26100.0"
set "PATH=%MSVC%\bin\Hostx64\x64;%KIT%\bin\%KITV%\x64;%PATH%"
set "INCLUDE=%MSVC%\include;%KIT%\Include\%KITV%\ucrt;%KIT%\Include\%KITV%\shared;%KIT%\Include\%KITV%\um"
set "LIB=%MSVC%\lib\x64;%KIT%\Lib\%KITV%\ucrt\x64;%KIT%\Lib\%KITV%\um\x64"
cd /d "%~dp0..\win\build"
set "DEFS=/DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_WIN32_WINNT=0x0A00"
set "OPTS=/nologo /c /W4 /permissive- /guard:cf /EHsc /std:c++20 /O2 /MT /Fo"

for %%T in (ldb-bypass ldb-bypass-user) do (
  for %%S in (main util hook ui shots switcher license grab) do (
    echo compiling %%S for %%T
    cl %DEFS% %OPTS%CMakeFiles\%%T.dir\src\%%S.cpp.obj ..\src\%%S.cpp || exit /b 1
  )
)

set "LIBS=user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib shlwapi.lib psapi.lib dwmapi.lib version.lib windowscodecs.lib bcrypt.lib uxtheme.lib advapi32.lib UIAutomationCore.lib kernel32.lib uuid.lib comdlg32.lib"
for %%T in (ldb-bypass ldb-bypass-user) do (
  rc /nologo /fo CMakeFiles\%%T.dir\app.rc.res ..\app.rc || exit /b 1
  link /nologo /OUT:%%T.exe /INCREMENTAL:NO /SUBSYSTEM:WINDOWS /GUARD:CF /DYNAMICBASE /HIGHENTROPYVA /MANIFEST:NO ^
    CMakeFiles\%%T.dir\src\*.obj CMakeFiles\%%T.dir\app.rc.res %LIBS% || exit /b 1
)
echo LINK-NOW DONE
exit /b 0

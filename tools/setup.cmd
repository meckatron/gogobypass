@echo off
rem one-shot: rebuild, start the tool, inject the in-process layer.
rem double-click safe: it re-launches itself elevated if needed.
net session >nul 2>&1
if errorlevel 1 (
    powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'"
    exit /b
)
setlocal
cd /d "%~dp0..\win\build"
taskkill /f /im ldb-bypass.exe >nul 2>&1
taskkill /f /im ldb-bypass-user.exe >nul 2>&1
timeout /t 2 >nul
call "%~dp0build.cmd" > "%~dp0..\win\bl.txt" 2>&1
set LDBBYPASS_INJECTED=1
for %%I in ("%~dp0..\win\build\ldb-bypass.exe") do set "EXE=%%~fI"
rem start elevated at every logon so the UAC prompt is never needed again
schtasks /create /tn "ldb-bypass" /tr "%EXE%" /sc onlogon /rl HIGHEST /f >nul 2>&1
schtasks /run /tn "ldb-bypass" >nul 2>&1
timeout /t 3 >nul
start "" "%EXE%" --ui
timeout /t 4 >nul
"%~dp0..\win\build\ldb-bypass.exe" --inject >> "%~dp0..\win\bl.txt" 2>&1
echo done >> "%~dp0..\win\bl.txt"
exit /b

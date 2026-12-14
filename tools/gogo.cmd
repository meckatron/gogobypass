@echo off
rem launcher for the shortcut: start elevated through the logon task (no UAC), then open the window
schtasks /run /tn ldb-bypass >nul 2>&1
timeout /t 2 >nul
start "" "%~dp0..\win\build\ldb-bypass.exe" --ui

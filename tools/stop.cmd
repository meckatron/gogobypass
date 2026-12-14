@echo off
"%~dp0..\win\build\ldb-bypass-user.exe" --stop
timeout /t 2 /nobreak >nul

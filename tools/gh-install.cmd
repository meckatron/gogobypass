@echo off
winget install --id GitHub.cli -e --silent --accept-package-agreements --accept-source-agreements > "%TEMP%\gh-install.log" 2>&1
echo exit=%errorlevel% >> "%TEMP%\gh-install.log"
setx PATH "%PATH%;%ProgramFiles%\GitHub CLI" >nul 2>&1

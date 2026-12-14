@echo off
title github login (https) - complete it, keep this window open
"%~dp0gh.cmd" auth login --hostname github.com --web --git-protocol https
"%~dp0gh.cmd" auth setup-git
echo.
echo ---- done, you can close this window ----
pause

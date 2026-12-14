@echo off
set "LIST=%~dp0steps.txt"
set "LINE=license ldb-bypass"
findstr /v /c:"%LINE%" "%LIST%" > "%LIST%.tmp"
move /y "%LIST%.tmp" "%LIST%" >nul
echo moved rc=%errorlevel%
type "%LIST%"

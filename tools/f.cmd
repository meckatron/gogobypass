@echo off
set "LINE=license ldb-bypass"
findstr /v /c:"%LINE%" "%~dp0steps.txt" > "%~dp0x.tmp"
echo --result--
type "%~dp0x.tmp"

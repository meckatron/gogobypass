@echo off
rem compiles every remaining line of steps.txt in one detached run, then links
rem (one detached run: no task ping-pong, nothing kills the chain mid-way)
setlocal
set "TRACE=%~dp0chain.log"
echo --- run >> "%TRACE%"
set "LIST=%~dp0steps.txt"
cd /d "%~dp0"
:loop
set "LINE="
for /f "usebackq delims=" %%L in ("%LIST%") do if not defined LINE set "LINE=%%L"
echo line=[%LINE%] >> "%TRACE%"
if not defined LINE goto done
findstr /v /l /x /c:"%LINE%" "%LIST%" > "%LIST%.tmp"
move /y "%LIST%.tmp" "%LIST%" >> "%TRACE%" 2>&1
for /f "tokens=1,2" %%A in ("%LINE%") do start "" /wait /min cmd /c "%~dp0one.cmd" %%A %%B
echo compiled rc=%errorlevel% >> "%TRACE%"
goto loop

:done
del "%~dp0next.txt" 2>nul
call "%~dp0link1.cmd" ldb-bypass
call "%~dp0link1.cmd" ldb-bypass-user

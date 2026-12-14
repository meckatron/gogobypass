@echo off
rem one build step per scheduler run; the OTHER task name is kept in next.txt
rem (a task cannot re-run itself while it is still running)
setlocal
set "TRACE=%~dp0chain.log"
echo --- run >> "%TRACE%"
set "LIST=%~dp0steps.txt"
set "NEXTFILE=%~dp0next.txt"
set "NEXT=ldb-stepB"
if exist "%NEXTFILE%" < "%NEXTFILE%" set /p NEXT=
set "LINE="
for /f "usebackq delims=" %%L in ("%LIST%") do if not defined LINE set "LINE=%%L"
echo line=[%LINE%] next=[%NEXT%] >> "%TRACE%"
if not defined LINE goto done
findstr /v /c:"%LINE%" "%LIST%" > "%LIST%.tmp"
move /y "%LIST%.tmp" "%LIST%" >> "%TRACE%" 2>&1
echo moved rc=%errorlevel% >> "%TRACE%"
for /f "tokens=1,2" %%A in ("%LINE%") do call "%~dp0one.cmd" %%A %%B
echo compiled rc=%errorlevel% >> "%TRACE%"
if /i "%NEXT%"=="ldb-stepA" (echo ldb-stepB>"%NEXTFILE%") else (echo ldb-stepA>"%NEXTFILE%")
schtasks /run /tn "%NEXT%" >nul
exit /b 0

:done
del "%NEXTFILE%" 2>nul
call "%~dp0link1.cmd" ldb-bypass
call "%~dp0link1.cmd" ldb-bypass-user

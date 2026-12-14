@echo off
rem one build step per scheduler run; the OTHER task name is kept in next.txt
rem (a task cannot re-run itself while it is still running)
setlocal
set "LIST=%~dp0steps.txt"
set "NEXTFILE=%~dp0next.txt"
set "NEXT=ldb-stepB"
if exist "%NEXTFILE%" < "%NEXTFILE%" set /p NEXT=
set "LINE="
for /f "usebackq delims=" %%L in ("%LIST%") do if not defined LINE set "LINE=%%L"
if not defined LINE goto done
findstr /v /x /c:"%LINE%" "%LIST%" > "%LIST%.tmp"
move /y "%LIST%.tmp" "%LIST%" >nul
for /f "tokens=1,2" %%A in ("%LINE%") do call "%~dp0one.cmd" %%A %%B
if /i "%NEXT%"=="ldb-stepA" (echo ldb-stepB>"%NEXTFILE%") else (echo ldb-stepA>"%NEXTFILE%")
schtasks /run /tn "%NEXT%" >nul
exit /b 0

:done
del "%NEXTFILE%" 2>nul
call "%~dp0link1.cmd" ldb-bypass
call "%~dp0link1.cmd" ldb-bypass-user

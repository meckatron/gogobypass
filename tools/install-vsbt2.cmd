@echo off
rem Direct bootstrapper path: winget's --override path failed with 0x80070490.
set LOG=%~dp0..\winget-vsbt.log
set EXE=%TEMP%\vs_BuildTools.exe
echo === %DATE% %TIME% direct bootstrapper attempt === >> "%LOG%"
powershell -NoProfile -Command "Invoke-WebRequest -Uri 'https://download.microsoft.com/download/f3f04bbe-7fdf-4462-9a07-dc3fb104a498/8931e33d-d3b2-4d9b-aa9b-571d83fa39fb/vs_BuildTools.exe' -OutFile '%EXE%'" >> "%LOG%" 2>&1
echo download exit=%ERRORLEVEL% >> "%LOG%"
"%EXE%" --quiet --wait --norestart --nocache --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended >> "%LOG%" 2>&1
echo install exit=%ERRORLEVEL% >> "%LOG%"

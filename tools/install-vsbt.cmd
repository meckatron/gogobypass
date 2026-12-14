@echo off
rem Elevated prep: install VS Build Tools with the C++ workload + SDK.
set LOG=%~dp0..\winget-vsbt.log
echo === %DATE% %TIME% elevated retry === >> "%LOG%"
winget install --id Microsoft.VisualStudio.2022.BuildTools --silent --accept-package-agreements --accept-source-agreements --override "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended" >> "%LOG%" 2>&1
echo exit=%ERRORLEVEL% >> "%LOG%"

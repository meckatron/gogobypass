@echo off
rem restarts the app task: end, wait, run
schtasks /end /tn ldb-bypass >> "%~dp0restart.log" 2>&1
ping -n 3 127.0.0.1 >nul
schtasks /run /tn ldb-bypass >> "%~dp0restart.log" 2>&1

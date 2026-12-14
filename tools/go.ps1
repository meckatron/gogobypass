# one elevated pass: stop the old instance, build both binaries, start fresh, inject the payload
$root = Split-Path -Parent $PSCommandPath | Split-Path -Parent
$log = Join-Path $env:TEMP 'ldb-go.log'
"start $(Get-Date -Format o)" | Out-File $log -Encoding utf8
taskkill /f /im ldb-bypass.exe 2>&1 | Out-File $log -Append
Start-Sleep 2
& "$root\tools\build.cmd" *>> $log
"build exit $LASTEXITCODE" | Out-File $log -Append
Start-Sleep 1
$env:LDBBYPASS_INJECTED = '1'
Start-Process "$root\win\build\ldb-bypass.exe" | Out-Null
Start-Sleep 4
Start-Process "$root\win\build\ldb-bypass.exe" -ArgumentList '--inject' -Wait | Out-Null
"inject exit" | Out-File $log -Append
Start-Process "$root\win\build\ldb-bypass.exe" -ArgumentList '--ui' | Out-Null
"done $(Get-Date -Format o)" | Out-File $log -Append

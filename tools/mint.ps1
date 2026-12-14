# mints a customer licence key
#   .\mint.ps1 -Machine <16 hex> -Days 365      (use -Days 0 for lifetime)
# machine id: shown in the app footer / printed by the app log line "machine="
param([Parameter(Mandatory=$true)][string]$Machine, [int]$Days = 365, [string]$Note = '')
$ErrorActionPreference = 'Stop'
$priv = Join-Path $PSScriptRoot 'keys\private.pem'

if (-not (Test-Path $priv)) { Write-Host 'run keygen.ps1 first'; exit 1 }
$m = $Machine.Trim().ToLower()
if ($m.Length -ne 16) { Write-Host 'machine must be 16 hex chars'; exit 1 }

# payload: ver, 8-byte machine prefix, expiry as days since 2024-01-01 (LE), pad
$payload = [byte[]]@(1) + [byte[]]($m -split '(..)' | Where-Object { $_ } | ForEach-Object { [Convert]::ToByte($_, 16) })
if ($Days -le 0) { $payload += [byte[]]@(0xff, 0xff, 0xff, 0xff) }
else {
  $d = [uint32]([datetime]::SpecifyKind((Get-Date).Date.AddDays($Days), 'Utc') - [datetime]::SpecifyKind([datetime]'2024-01-01', 'Utc')).Days
  $payload += [BitConverter]::GetBytes($d)
}
$payload += [byte[]]@(0)

$json = Get-Content $priv -Raw | ConvertFrom-Json
$cp = [System.Security.Cryptography.ECParameters]::new()
$cp.Curve = [System.Security.Cryptography.ECCurve+NamedCurves]::nistP256
$cp.D = [Convert]::FromBase64String($json.d)
$q = [System.Security.Cryptography.ECPoint]::new()
$q.X = [Convert]::FromBase64String($json.x)
$q.Y = [Convert]::FromBase64String($json.y)
$cp.Q = $q
$ec = [System.Security.Cryptography.ECDsa]::Create()
$ec.ImportParameters($cp)
$sig = $ec.SignData([byte[]]([Text.Encoding]::ASCII.GetBytes('GGB1') + $payload), [System.Security.Cryptography.HashAlgorithmName]::SHA256)

$b64 = { param($b) [Convert]::ToBase64String($b).TrimEnd('=').Replace('+','-').Replace('/','_') }
$key = 'GGB1.' + (& $b64 $payload) + '.' + (& $b64 $sig)
$key -split '(.{48})' | Where-Object { $_ } | ForEach-Object { $_ }
if ($Note) { Write-Host "note: $Note" }

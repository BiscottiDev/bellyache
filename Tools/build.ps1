# Compiles the game. Tools\build.ps1 [-Target editor|game] [-Config Development|Shipping]
param([string]$Target = 'editor', [string]$Config = 'Development')
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$name = if ($Target -eq 'game') { 'Bellyache' } else { 'BellyacheEditor' }
New-Item -ItemType Directory -Force "$root\Saved" | Out-Null
$log = "$root\Saved\build_$name.log"
$sw = [Diagnostics.Stopwatch]::StartNew()
& "$ue\Engine\Build\BatchFiles\Build.bat" $name Win64 $Config "-Project=$root\Bellyache.uproject" -WaitMutex -NoHotReloadFromIDE | Out-File -Encoding utf8 $log
$code = $LASTEXITCODE
Select-String -Path $log -Pattern 'error [A-Z]+\d+|error:|fatal|Unable to|LNK\d+|warning C' | ForEach-Object { $_.Line -replace [regex]::Escape("$root\Source\"), '' } | Sort-Object -Unique | Select-Object -First 40
"exit $code after $([int]$sw.Elapsed.TotalSeconds) s"
exit $code

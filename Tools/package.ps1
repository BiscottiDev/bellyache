# Makes the finished game.  Tools\package.ps1 [-Config Shipping]   ->  Packaged\Windows\Bellyache.exe
param([string]$Config = 'Shipping')
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$log = "$root\Saved\package.log"
$sw = [Diagnostics.Stopwatch]::StartNew()
& "$ue\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$root\Bellyache.uproject" -noP4 -platform=Win64 "-clientconfig=$Config" -build -cook -stage -pak -iostore -compressed -archive "-archivedirectory=$root\Packaged" -utf8output -unattended -nodebuginfo -prereqs | Out-File -Encoding utf8 $log
$code = $LASTEXITCODE
Select-String -Path $log -Pattern 'BUILD SUCCESSFUL|BUILD FAILED|error [A-Z]+\d+|: Error:|AutomationTool exiting|ERROR:' | Select-Object -First 25 | ForEach-Object { $_.Line }
"exit $code after $([int]$sw.Elapsed.TotalSeconds) s"
exit $code

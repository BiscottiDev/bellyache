# Turns the sources in Art into assets of the game.   Tools\assets.ps1 mat [-Name M_Sky+M_Race]     Tools\assets.ps1 snd | mesh | tex | mat+tex | all
param([string]$Only = 'mat', [string]$Name = '', [switch]$Force)
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$log = "$root\Saved\assets_$Only.log"
$a = @("$root\Bellyache.uproject", '-run=TipImport', '-unattended', '-nopause', '-nosplash', '-NoLogTimes', "-abslog=$log")
if ($Only -ne 'all') { $a += "-only=$Only" }
if ($Name) { $a += "-name=$Name" }
if ($Force) { $a += '-force' }
$sw = [Diagnostics.Stopwatch]::StartNew()
& "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @a | Out-Null
$code = $LASTEXITCODE
Select-String -Path $log -Pattern 'LogTipMat|LogTipImport|Fatal|Assertion|Error' | Where-Object { $_.Line -notmatch 'aqProf|VtuneApi|UnifiedError|LogTemp|LogInit|LogCsv|LogConfig|LogModule' } | Select-Object -Last 14 | ForEach-Object { $_.Line }
"exit $code after $([int]$sw.Elapsed.TotalSeconds) s"
# Lets drivers race every level, much faster than any clock.  Tools\bot.ps1 [-Level 3] [-Seeds 6]
# Proves that every level, short cut and fish can be had, and says how long somebody good needs, and somebody like us.
param([int]$Level = 0, [int]$Seeds = 6, [switch]$Deaths)
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$log = "$root\Saved\bot_$Level.log"
$a = @("$root\Bellyache.uproject", '-run=BellyBot', "-level=$Level", "-seeds=$Seeds", '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLogTimes', "-abslog=$log")
if ($Deaths) { $a += '-deaths' }
$sw = [Diagnostics.Stopwatch]::StartNew()
& "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @a | Out-Null
$code = $LASTEXITCODE
Select-String -Path $log -Pattern 'Display: BOT |Fatal|Assertion|Error:' | ForEach-Object { $_.Line -replace '^LogTip: Display: ', '' }
"exit $code after $([int]$sw.Elapsed.TotalSeconds) s"
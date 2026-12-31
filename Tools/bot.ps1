# Lets the bot play. Tools\bot.ps1 [-Level 3] [-Width 400] [-Write]   (-Write makes the rivals and medal times anew)
param([int]$Level = 0, [int]$Width = 400, [switch]$Write, [switch]$Clumsy, [int]$Near = -1)
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$log = "$root\Saved\bot_$Level.log"
$a = @("$root\Bellyache.uproject", '-run=BellyBot', "-level=$Level", "-width=$Width", '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLogTimes', "-abslog=$log")
if ($Write) { $a += '-write' }
if ($Clumsy) { $a += '-clumsy' }
if ($Near -ge 0) { $a += "-near=$Near" }
$sw = [Diagnostics.Stopwatch]::StartNew()
& "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @a | Out-Null
$code = $LASTEXITCODE
Select-String -Path $log -Pattern 'Display: BOT |Fatal|Assertion|Error:' | ForEach-Object { $_.Line -replace '^LogTip: Display: ', '' }
"exit $code after $([int]$sw.Elapsed.TotalSeconds) s"

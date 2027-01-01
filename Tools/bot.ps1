# Lets drivers race every level, much faster than any clock.  Tools\bot.ps1 [-Level 3] [-Seeds 6]
# Proves that every level, short cut and fish can be had, and says how long somebody good needs, and somebody like us.
# -Jumps: goes over every ramp at every speed instead, and says who ends up on a road that is not theirs.
# -Fast: how fast can it be at all? The best driver many times over, taking corners harder and harder. The medals of the last five come from there.
# -Profile: heights, slopes, bends and speeds of one level, every so many metres.  -Cuts: places of one level where a short cut would make sense.
param([int]$Level = 0, [int]$Seeds = 6, [switch]$Deaths, [switch]$Jumps, [switch]$Fast, [switch]$Profile, [switch]$Cuts, [int]$Every = 50)
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$log = "$root\Saved\bot_$Level$(if ($Jumps) { 'j' } elseif ($Profile) { 'p' } elseif ($Cuts) { 'c' } elseif ($Fast) { 'f' }).log"
$a = @("$root\Bellyache.uproject", '-run=BellyBot', "-level=$Level", "-seeds=$Seeds", '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLogTimes', "-abslog=$log")
if ($Deaths) { $a += '-deaths' }
if ($Jumps) { $a += '-jumps' }
if ($Fast) { $a += '-fast' }
if ($Profile) { $a += '-profile', "-every=$Every" }
if ($Cuts) { $a += '-cuts' }
$sw = [Diagnostics.Stopwatch]::StartNew()
& "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @a | Out-Null
$code = $LASTEXITCODE
Select-String -Path $log -Pattern 'Display: BOT |Fatal|Assertion|Error:' | ForEach-Object { $_.Line -replace '^LogTip: Display: ', '' }
"exit $code after $([int]$sw.Elapsed.TotalSeconds) s"
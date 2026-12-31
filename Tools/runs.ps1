# What people did in the corners: the ghosts of the game, or a pilot who never brakes.  Tools\runs.ps1 [-Folder ...] [-Wild] [-All]
param([string]$Folder = "$env:LOCALAPPDATA\Bellyache\Saved\Ghosts", [switch]$Wild, [switch]$All, [string]$Slot = '', [string]$Set = '', [int]$Hands = 0, [int]$Person = 3, [string]$Trace = '')
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$log = "$root\Saved\runs$Slot.log"
$a = @("$root\Bellyache.uproject", '-run=BellyBot', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLogTimes', "-abslog=$log")
if ($Wild) { $a += '-wild', "-hands=$Hands", "-person=$Person" } else { $a += "-runs=$($Folder -replace '\\', '/')" }
if ($All) { $a += '-all' }
if ($Trace) { $a = $a | Where-Object { $_ -notmatch '^-(runs|wild|all|hands|person)' }; $a += "-trace=$Trace", "-hands=$Hands", "-person=$Person" }
if ($Set) { $a += "-set=$Set" }
& "$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" @a | Out-Null
Get-Content $log -Encoding UTF8 | Where-Object { $_ -match 'Display: BOT |^\s+\d+ m, radius|Fatal|Assertion' } | ForEach-Object { $_ -replace '^LogTip: Display: ', '' }

# Plays by itself and takes pictures (Saved\Shots).
#   Tools\shots.ps1 menus                 every page once
#   Tools\shots.ps1 tour -Level 1,2,3     looks at a level from twelve places
#   Tools\shots.ps1 tour -Level 6 -At 900:600,2400:675:12:40     at metre 900 at 600 (0 sunrise, 225 noon, 450 sunset, 675 midnight of 900), at 2400 looking 12 up and 40 to the right; c2/1500 is metre 1500 on the second short cut
#   Tools\shots.ps1 play -Level 1,2,3     whole races, driven by a pilot      [-Rivals 0..2, 3 nobody] [-Pilot 0 the best, 1 used to it, 2 first evening, 4 drifts through everything]
#   Tools\shots.ps1 speed -Level 10       how long a picture takes, in real time, half a minute
#   Tools\shots.ps1 show -Level 11        the race behind the menus, as it is filmed there
#   Tools\shots.ps1 death -Level 2 | clock -Level 1 | grand | net     [-Slot x: with a save file of its own]
#   Tools\shots.ps1 keys                  presses every key and button there is
#   Tools\shots.ps1 pad -Steam           16 seconds with a pad in somebody's hands, or with the pretended one (Tools\xpad.cpp): what reaches the game
#   Tools\shots.ps1 mix -Level 1,7        start, last lap and finish in real time; what could be heard goes into Saved\Shots\mix_<level>.wav, the loudspeakers stay silent
#   Tools\shots.ps1 steam     opens a private race on Steam and leaves it (Steam must run; it shows you in "Spacewar" meanwhile)
#   Tools\shots.ps1 steamnet  two programs race through Steam's driver on this machine.   menus -Steam: the pages as they look with friends
#   -Exe Packaged\Windows\Bellyache\Binaries\Win64\Bellyache-Win64-Shipping.exe     tests the finished game
param([string]$Kind = 'menus', [int[]]$Level = @(1), [int]$AtOnce = 3, [string]$Exe = '', [string]$Size = '1600x900', [int]$Limit = 75, [int]$Rivals = 1, [int]$Pilot = 0, [string]$Slot = '', [switch]$Steam, [string]$At = '', [string]$More = '')
$root = Split-Path $PSScriptRoot
$ue = if ($env:UE_ROOT) { $env:UE_ROOT } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
$out = "$root\Saved\Shots"
New-Item -ItemType Directory -Force $out | Out-Null
$w, $h = $Size -split 'x'
function Start-One([string]$What, [int]$N, [string]$More) {
	$log = "$root\Saved\test_${What}_$N.log"
	$said = "$out\test_${What}_$N.txt"
	if (Test-Path $said) { Remove-Item $said }
	$a = "-bellytest=$What -bellylevel=$N -bellyout=`"$out`" -windowed -resx=$w -resy=$h -nosplash $(if ($What -in 'mix', 'steam', 'host', 'join') { '-bellytape' } else { '-nosound' }) -unattended -NoLogTimes -bellyrivals=$Rivals -bellypilot=$Pilot -abslog=`"$log`" $More"
	$a += if ($Steam -or $Kind -like 'steam*') { ' -bellyfriends' } else { ' -nosteam' }
	if ($Kind -eq 'steamnet') { $a += ' -bellyloop' }
	if ($Slot) { $a += " -bellyslot=$Slot" }
	if ($At) { $a += " -bellyat=$At" }
	if ($script:Extra) { $a += " $script:Extra" }
	# the finished game keeps everything in the folder of whoever plays: a test has one of its own
	if ($Exe) { $a += " -userdir=`"$root\Saved\player`"" }
	if ($Exe) { $p = Start-Process $Exe -ArgumentList $a -PassThru } else { $p = Start-Process "$ue\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$root\Bellyache.uproject`" -game $a" -PassThru }
	[pscustomobject]@{ P = $p; Log = $log; Said = $said }
}
$script:Extra = $More
$sw = [Diagnostics.Stopwatch]::StartNew()
$jobs = @(if ($Kind -in 'net', 'steamnet') { @{ K = 'host'; N = 0; M = '-tipname=Hosty -tipcolour=1 -tiphat=beanie' }; @{ K = 'join'; N = 0; M = '-tipname=Guesty -tipcolour=6' } } else { foreach ($n in $Level) { @{ K = $Kind; N = $n; M = '' } } })
if ($Kind -in 'net', 'steamnet') { $AtOnce = 2 }
$all = @()
foreach ($j in $jobs) {
	while (@($all | Where-Object { -not $_.P.HasExited }).Count -ge $AtOnce) { Start-Sleep -Milliseconds 300 }
	$all += Start-One $j.K $j.N $j.M
}
foreach ($x in $all) {
	$left = [int][Math]::Max(1000, $Limit * 1000 - $sw.ElapsedMilliseconds)
	if (-not $x.P.WaitForExit($left)) { "TIMEOUT $($x.Log)"; $x.P.Kill() }
	if (Test-Path $x.Said) { Get-Content $x.Said } else { "NOTHING SAID $($x.Said)" }
	# the finished game writes no log
	if (-not $Exe) { Select-String -Path $x.Log -Pattern 'Fatal|Assertion|Ensure|Missing asset|Failed to compile|\): error|: error: |LogTip: (Error|Warning)|LogMaterial: (Error|Warning)|LogNet: (Error|Warning)' | Select-Object -First 25 | ForEach-Object { $_.Line } }
}
"$([int]$sw.Elapsed.TotalSeconds) s"

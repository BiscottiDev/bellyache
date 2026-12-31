# Tries several sets of numbers of the rules at the same time.   Tools\try.ps1 'Mu:2.6','Mu:3.4,Wing:56' [-Person 3 never brakes, 4 brakes a little late, 5 never brakes but drifts] [-Hands 0 holds keys, 1 taps, 2 stick]
param([string[]]$Sets, [int]$Hands = 2, [int[]]$Person = @(3, 4, 5))
$root = Split-Path $PSScriptRoot
$i = 0
$jobs = foreach ($s in $Sets) { foreach ($h in $Person) { $i++; $f = "$root\Saved\run_try$i.txt"; $p = Start-Process powershell -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$PSScriptRoot\runs.ps1`" -Wild -Hands $Hands -Person $h -Slot _try$i -Set `"$s`"" -PassThru -WindowStyle Hidden -RedirectStandardOutput $f; [pscustomobject]@{ P = $p; N = "person $h  $s"; F = $f } } }
foreach ($j in $jobs) {
	$null = $j.P.WaitForExit(100000)
	$s = Get-Content $j.F | ForEach-Object { if ($_ -match 'together: (\d+) s, (\d+) barriers, (\d+) km/h lost at each, (\d+) of (\d+) corners') { [pscustomobject]@{ T = [int]$Matches[1]; B = [int]$Matches[2]; L = [int]$Matches[3]; C = 100.0 * [int]$Matches[4] / [int]$Matches[5] } } }
	'{0,-64} {1,5:0} s  {2,4:0} barriers  {3,3:0} km/h each  {4,3:0}% of corners' -f $j.N, ($s | Measure-Object T -Average).Average, ($s | Measure-Object B -Average).Average, ($s | Measure-Object L -Average).Average, ($s | Measure-Object C -Average).Average
}

# A shaky, slow player tries every level, all at the same time.  Tools\clumsy.ps1
$root = Split-Path $PSScriptRoot
$sw = [Diagnostics.Stopwatch]::StartNew()
$p = 1..10 | ForEach-Object { Start-Process powershell -ArgumentList "-NoProfile -ExecutionPolicy Bypass -Command `"& '$PSScriptRoot\bot.ps1' -Level $_ -Clumsy | Out-File '$root\Saved\clumsy_$_.txt' -Width 300`"" -PassThru -WindowStyle Hidden; if ($_ -eq 5) { Start-Sleep 4 } }
$p | ForEach-Object { $_.WaitForExit() }
1..10 | ForEach-Object { Get-Content "$root\Saved\clumsy_$_.txt" | Where-Object { $_ -match 'clumsy:|rror|exit [^0]' } }
"$([int]$sw.Elapsed.TotalSeconds) s"

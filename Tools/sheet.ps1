param([string]$Pattern,[string]$To,[int]$Cols=3,[int]$W=960)
Add-Type -AssemblyName System.Drawing
$f=@(Get-ChildItem "$(Split-Path $PSScriptRoot)\Saved\Shots" -Filter *.png | Where-Object { $_.Name -like $Pattern } | Sort-Object Name); $h=[int]($W*9/16); $rows=[Math]::Ceiling($f.Count/$Cols)
$b=New-Object Drawing.Bitmap ($W*$Cols),($h*$rows); $g=[Drawing.Graphics]::FromImage($b); $g.InterpolationMode='HighQualityBicubic'
for($i=0;$i -lt $f.Count;$i++){ $m=[Drawing.Image]::FromFile($f[$i].FullName); $g.DrawImage($m,($i%$Cols)*$W,[Math]::Floor($i/$Cols)*$h,$W,$h); $m.Dispose() }
$b.Save($To,[Drawing.Imaging.ImageFormat]::Jpeg); $b.Dispose(); "$($f.Count) pictures"

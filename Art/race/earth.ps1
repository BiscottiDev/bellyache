# The Earth as one sees it from the Moon (circuit 14): Art\textures\T_earth.png, land and, where the opacity usually is, clouds;
# Art\textures\T_earth_m.png, the lights of the cities. Made from three pictures, which are fetched if they are not there yet:
#   land     Land shallow topo, NASA Goddard Space Flight Center, picture by Reto Stoeckli; public domain
#   lights   Earth's City Lights, NASA, from data of the DMSP satellites; public domain
#   clouds   Solar System Scope, https://www.solarsystemscope.com/textures/ ; CC BY 4.0. Changed: smaller, only its brightness is used
param([string]$To = "$PSScriptRoot\..\textures", [string]$Raw = "$PSScriptRoot\..\..\Saved\earth")
$ErrorActionPreference = 'Stop'
$To = (Resolve-Path $To).Path
New-Item -ItemType Directory -Force $Raw | Out-Null
$Raw = (Resolve-Path $Raw).Path
foreach ($f in @('land.jpg', 'Land_shallow_topo_2048.jpg', 3840), @('lights.jpg', "Earth's_City_Lights_by_DMSP,_1994-1995_(large).jpg", 1920), @('cloud.jpg', 'Solarsystemscope_texture_2k_earth_clouds.jpg', 1920)) {
	$file = Join-Path $Raw $f[0]
	if (Test-Path $file) { continue }
	curl.exe -sS -f -L --max-time 60 -A 'earth-texture/1.0' -o $file ('https://commons.wikimedia.org/wiki/Special:FilePath/' + [Uri]::EscapeDataString($f[1]) + '?width=' + $f[2])
	if ($LASTEXITCODE) { throw "could not fetch $($f[1])" }
}
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class EarthPack
{
	static byte[] Read(string f, int w, int h)
	{
		using (var src = Image.FromFile(f)) using (var b = new Bitmap(w, h, PixelFormat.Format32bppArgb))
		{
			using (var g = Graphics.FromImage(b)) using (var a = new ImageAttributes())
			{
				g.InterpolationMode = InterpolationMode.HighQualityBicubic;
				g.PixelOffsetMode = PixelOffsetMode.HighQuality;
				a.SetWrapMode(WrapMode.TileFlipXY);
				g.DrawImage(src, new Rectangle(0, 0, w, h), 0, 0, src.Width, src.Height, GraphicsUnit.Pixel, a);
			}
			var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
			var r = new byte[w * h * 4];
			Marshal.Copy(d.Scan0, r, 0, r.Length);
			b.UnlockBits(d);
			return r;
		}
	}
	static void Write(string f, byte[] p, int w, int h)
	{
		using (var b = new Bitmap(w, h, PixelFormat.Format32bppArgb))
		{
			var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
			Marshal.Copy(p, 0, d.Scan0, p.Length);
			b.UnlockBits(d);
			b.Save(f, ImageFormat.Png);
		}
	}
	public static void Go(string dir, string to)
	{
		int w = 2048, h = 1024;
		var a = Read(dir + "\\land.jpg", w, h);
		var c = Read(dir + "\\cloud.jpg", w, h);
		for (int i = 0; i < a.Length; i += 4) a[i + 3] = c[i + 1];
		Write(to + "\\T_earth.png", a, w, h);
		w = 1024; h = 512;
		var l = Read(dir + "\\lights.jpg", w, h);
		for (int i = 0; i < l.Length; i += 4)
		{
			int m = Math.Min(l[i + 1], l[i + 2]) - 42;
			byte v = (byte)Math.Max(0, Math.Min(255, m * 1.9));
			l[i] = l[i + 1] = l[i + 2] = v;
			l[i + 3] = 255;
		}
		Write(to + "\\T_earth_m.png", l, w, h);
	}
}
"@
[EarthPack]::Go($Raw, $To)
Get-ChildItem $To -Filter 'T_earth*.png' | ForEach-Object { '{0}  {1}' -f $_.Name, $_.Length }
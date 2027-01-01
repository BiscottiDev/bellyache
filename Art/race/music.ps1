# Brings the music into the game: fetches it, measures how loud it is and writes Content\Data\music.txt.   Art\race\music.ps1
# All of it is by MintoDog, from https://opengameart.org/users/mintodog , and in the public domain (CC0).
# Every circuit has a piece and a wilder one for the last lap. The files are used as they come, each one loops exactly.
param([string]$From = '')                      # a folder where the files are already, named like here
$root = Split-Path (Split-Path $PSScriptRoot)
$out = "$root\Content\Data\music"
$load = if ($From) { $From } else { "$root\Saved\music" }
New-Item -ItemType Directory -Force $out, $load | Out-Null
$site = 'https://opengameart.org/sites/default/files/'
# name, file, beats per minute, title
$all = @(
	@('title', 'racing_game_title_bpm140_0.ogg', 140, 'Racing Game Title'),
	@('menu', 'racing_game_menu_bpm165_0.ogg', 165, 'Racing Game Menu'),
	@('sunny', 'sunny_city_bpm120_0.ogg', 120, 'Sunny City'),
	@('sunny_last', 'sunny_city_climax_bpm135_0.ogg', 135, 'Sunny City'),
	@('street', 'sky_blue_street_bpm165_0.ogg', 165, 'Sky Blue Street'),
	@('street_last', 'sky_blue_street_climax_bpm180_0.ogg', 180, 'Sky Blue Street'),
	@('raceway', 'pure_raceway_bpm160_0.ogg', 160, 'Pure Raceway'),
	@('raceway_last', 'pure_raceway_climax_bpm175_0.ogg', 175, 'Pure Raceway'),
	@('highway', 'cool_highway_remake_bpm140_0.ogg', 140, 'Cool Highway'),
	@('highway_last', 'cool_highway_climax_remake_bpm155_0.ogg', 155, 'Cool Highway'),
	@('roadway', 'hot_roadway_remake_bpm160_0.ogg', 160, 'Hot Roadway'),
	@('roadway_last', 'hot_roadway_climax_remake_bpm175_0.ogg', 175, 'Hot Roadway'),
	@('neon', 'neon_sign_circuit_remake_bpm145_0.ogg', 145, 'Neon Sign Circuit'),
	@('neon_last', 'neon_sign_circuit_climax_remake_bpm160_0.ogg', 160, 'Neon Sign Circuit'),
	@('stadium', 'fever_stadium_bpm165_0.ogg', 165, 'Fever Stadium'),
	@('stadium_last', 'fever_stadium_climax_bpm180_0.ogg', 180, 'Fever Stadium'),
	@('blossom', 'blossom_mountain_remake_bpm140_0.ogg', 140, 'Blossom Mountain'),
	@('blossom_last', 'blossom_mountain_climax_remake_bpm155_0.ogg', 155, 'Blossom Mountain'),
	@('jungle', 'joyful_jungle_bpm140_0.ogg', 140, 'Joyful Jungle'),
	@('jungle_last', 'joyful_jungle_climax_bpm155_0.ogg', 155, 'Joyful Jungle'),
	@('darkness', 'darkness_road_remake_bpm165_0.ogg', 165, 'Darkness Road'),
	@('darkness_last', 'darkness_road_climax_remake_bpm180_0.ogg', 180, 'Darkness Road'),
	# the five for experts: what waits at the end is mostly a boss
	@('cavern', 'strange_factory_bpm100_0.ogg', 100, 'Strange Factory'),
	@('cavern_last', 'strange_factory_climax_bpm200_0.ogg', 200, 'Strange Factory'),
	@('magma', 'heat_battle_bpm180_0.ogg', 180, 'Heat Battle'),
	@('magma_last', 'heat_boss_battle_bpm165_0.ogg', 165, 'Heat Boss Battle'),
	@('abyss', 'ocean_trance_bpm140_0.ogg', 140, 'Ocean Trance'),
	@('abyss_last', 'trance_boss_battle_bpm150_0.ogg', 150, 'Trance Boss Battle'),
	@('orbit', 'space_battle_bpm130_0.ogg', 130, 'Space Battle'),
	@('orbit_last', 'space_boss_battle_bpm175_0.ogg', 175, 'Space Boss Battle'),
	@('aurora', 'sky_trance_bpm140_0.ogg', 140, 'Sky Trance'),
	@('aurora_last', 'trance_battle_bpm140_0.ogg', 140, 'Trance Battle'),
	# these seven come in one archive
	@('grid', 'zip:Start Grid (Jingle).ogg', 120, 'Start Grid'),
	@('final_lap', 'zip:Final Lap (Jingle).ogg', 120, 'Final Lap'),
	@('best_first', 'zip:Race Finish Best (Jingle).ogg', 132, 'Race Finish Best'),
	@('best', 'zip:Race Finish Best (Loop)_BPM132.ogg', 132, 'Race Finish Best'),
	@('good_first', 'zip:Race Finish Good (Jingle).ogg', 130, 'Race Finish Good'),
	@('good', 'zip:Race Finish Good (Loop)_BPM130.ogg', 130, 'Race Finish Good'),
	@('bad_first', 'zip:Race Finish Bad (Jingle).ogg', 100, 'Race Finish Bad'),
	@('bad', 'zip:Race Finish Bad (Loop)_BPM100.ogg', 100, 'Race Finish Bad'))
$zip = 'ogg_racing_game_finish_jingle.zip'
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Get-Piece([string]$File) {
	if (-not (Test-Path "$load\$File")) { curl.exe -sSfL --max-time 120 -A 'Mozilla/5.0' -o "$load\$File" "$site$File"; if ($LASTEXITCODE) { throw "could not fetch $File" } }
}
foreach ($a in $all) {
	$to = "$out\$($a[0]).ogg"
	if (Test-Path $to) { continue }
	if ($a[1].StartsWith('zip:')) {
		Get-Piece $zip
		$z = [IO.Compression.ZipFile]::OpenRead("$load\$zip")
		$e = $z.Entries | Where-Object { $_.Name -eq $a[1].Substring(4) }
		[IO.Compression.ZipFileExtensions]::ExtractToFile($e, $to)
		$z.Dispose()
	}
	else { Get-Piece $a[1]; Copy-Item "$load\$($a[1])" $to }
}
# ---- how loud is each? The decoder is the one of the engine
Add-Type -TypeDefinition @"
using System; using System.IO; using System.Runtime.InteropServices; using System.Collections.Generic; using System.Threading.Tasks;
public static class RaceMusic
{
	[DllImport("kernel32", CharSet = CharSet.Unicode)] public static extern IntPtr LoadLibrary(string n);
	const string Dll = "libvorbisfile_64.dll"; const CallingConvention C = CallingConvention.Cdecl;
	[DllImport(Dll, CallingConvention = C)] static extern int ov_fopen([MarshalAs(UnmanagedType.LPStr)] string path, IntPtr vf);
	[DllImport(Dll, CallingConvention = C)] static extern IntPtr ov_info(IntPtr vf, int link);
	[DllImport(Dll, CallingConvention = C)] static extern long ov_pcm_total(IntPtr vf, int link);
	[DllImport(Dll, CallingConvention = C)] static extern int ov_read(IntPtr vf, byte[] buf, int len, int big, int word, int sgned, out int bs);
	[DllImport(Dll, CallingConvention = C)] static extern int ov_clear(IntPtr vf);
	public static float[] Read(string path, out int rate, out int ch)
	{
		IntPtr vf = Marshal.AllocHGlobal(4096);
		for (int i = 0; i < 4096; i += 8) Marshal.WriteInt64(vf, i, 0);
		int e = ov_fopen(path, vf);
		if (e != 0) throw new Exception(path + ": ov_fopen " + e);
		IntPtr info = ov_info(vf, -1);
		ch = Marshal.ReadInt32(info, 4); rate = Marshal.ReadInt32(info, 8);
		float[] x = new float[ov_pcm_total(vf, -1) * ch]; byte[] b = new byte[65536]; long at = 0; int bs;
		while (true) { int n = ov_read(vf, b, b.Length, 0, 2, 1, out bs); if (n <= 0) break; for (int i = 0; i + 1 < n && at < x.Length; i += 2) x[at++] = BitConverter.ToInt16(b, i) / 32768f; }
		ov_clear(vf); Marshal.FreeHGlobal(vf);
		return x;
	}
	/** Loudness as in ITU-R BS.1770: what the ear hears, silence not counted */
	public static double Loud(float[] x, int ch, int rate)
	{
		double k = Math.Tan(Math.PI * 1681.974450955533 / rate), q = 0.7071752369554196, vh = Math.Pow(10, 3.999843853973347 / 20), vb = Math.Pow(vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
		double[] s = { (vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
		k = Math.Tan(Math.PI * 38.13547087602444 / rate); q = 0.5003270373238773; a0 = 1 + k / q + k * k;
		double[] h = { 1, -2, 1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
		int n = x.Length / ch, hop = rate / 10; double[] sum = new double[n / hop + 1];
		for (int c = 0; c < ch; ++c)
		{
			double a1 = 0, a2 = 0, b1 = 0, b2 = 0;
			for (int i = 0; i < n; ++i)
			{
				double w = x[i * ch + c] - s[3] * a1 - s[4] * a2, y = s[0] * w + s[1] * a1 + s[2] * a2; a2 = a1; a1 = w;
				double v = y - h[3] * b1 - h[4] * b2, z = h[0] * v + h[1] * b1 + h[2] * b2; b2 = b1; b1 = v;
				sum[i / hop] += z * z;
			}
		}
		var all = new List<double>();
		for (int i = 0; i + 4 <= n / hop; ++i) all.Add((sum[i] + sum[i + 1] + sum[i + 2] + sum[i + 3]) / (4.0 * hop));
		double gate = 1e-7;
		for (int turn = 0; turn < 2; ++turn) { double m = 0; int many = 0; foreach (double v in all) if (v > gate) { m += v; ++many; } if (many == 0) return -99; gate = turn == 0 ? 0.1 * m / many : m / many; }
		return -0.691 + 10 * Math.Log10(gate);
	}
	public static string[] Measure(string[] files)
	{
		var o = new string[files.Length];
		Parallel.For(0, files.Length, i => { int r, c; float[] x = Read(files[i], out r, out c); double top = 0; foreach (float v in x) top = Math.Max(top, Math.Abs(v)); o[i] = string.Format(System.Globalization.CultureInfo.InvariantCulture, "{0} {1} {2:0.00} {3:0.000} {4:0.000}", r, c, Loud(x, c, r), top, (double)(x.Length / c) / r); });
		return o;
	}
}
"@
$engine = if ($env:TIP_UE) { $env:TIP_UE } else { "$env:USERPROFILE\Epic Games\UE_5.9" }
foreach ($d in 'Ogg\Win64\VS2015\libogg_64', 'Vorbis\Win64\VS2015\libvorbis_64', 'Vorbis\Win64\VS2015\libvorbisfile_64') { if ([RaceMusic]::LoadLibrary("$engine\Engine\Binaries\ThirdParty\$d.dll") -eq [IntPtr]::Zero) { throw "no $d.dll in the engine" } }
$m = [RaceMusic]::Measure([string[]]($all | ForEach-Object { "$out\$($_[0]).ogg" }))
$inv = [Globalization.CultureInfo]::InvariantCulture
$lines = @('; made by Art/race/music.ps1: name, dB that make all of them equally loud, beats per minute, title. Music by MintoDog, CC0')
for ($i = 0; $i -lt $all.Count; ++$i) {
	$w = $m[$i].Split(' ')
	if ($w[0] -ne '44100' -or $w[1] -ne '2') { throw "$($all[$i][0]): the player wants 44100 Hz stereo, this is $($w[0]) Hz, $($w[1])" }
	$gain = -14.0 - [double]::Parse($w[2], $inv)
	$lines += [string]::Format($inv, '{0} {1:0.0} {2} {3}', $all[$i][0], $gain, $all[$i][2], $all[$i][3])
	[string]::Format($inv, '{0,-14} {1,6} LUFS  peak {2}  {3,8} s  {4,5:0.0} dB', $all[$i][0], $w[2], $w[3], $w[4], $gain)
}
[IO.File]::WriteAllText("$root\Content\Data\music.txt", ($lines -join "`n") + "`n")
"{0:n1} MB in {1} files" -f ((Get-ChildItem $out -File | Measure-Object Length -Sum).Sum / 1MB), $all.Count
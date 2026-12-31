# Makes the noises of the race: beans, scraping ice, a crowd of penguins, the start.   Art\race\sounds.ps1
# Everything is calculated, nothing recorded. Afterwards:  -run=TipImport -only=snd
$root = Split-Path (Split-Path $PSScriptRoot)
$out = "$root\Art\audio\wav"
New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -TypeDefinition @"
using System; using System.IO; using System.Collections.Generic;
public static class RaceNoise
{
	const int R = 48000;
	static Random Dice;
	static double U() { return Dice.NextDouble(); }
	static double G() { return Math.Sqrt(-2 * Math.Log(1 - U())) * Math.Cos(2 * Math.PI * U()); }
	class Band
	{
		double b0, a1, a2, x1, x2, y1, y2;
		public Band(double f, double q) { Set(f, q); }
		public void Set(double f, double q) { double w = 2 * Math.PI * f / R, al = Math.Sin(w) / (2 * q), a0 = 1 + al; b0 = al / a0; a1 = -2 * Math.Cos(w) / a0; a2 = (1 - al) / a0; }
		public double Run(double x) { double y = b0 * (x - x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
	}
	class Low { double k, y; public Low(double f) { k = 1 - Math.Exp(-2 * Math.PI * f / R); } public double Run(double x) { y += (x - y) * k; return y; } }
	static double Clip(double x) { return Math.Tanh(x); }

	public static string Save(string file, double[] x, double peak, bool loop)
	{
		double mean = 0, top = 1e-9, sum = 0;
		foreach (double v in x) mean += v / x.Length;
		for (int i = 0; i < x.Length; ++i) { x[i] -= mean; top = Math.Max(top, Math.Abs(x[i])); }
		if (loop)
		{
			// begins where it is quiet anyway: nobody hears where it is glued
			int at = 0; double best = 1e9; double[] y = (double[])x.Clone();
			for (int i = 1; i < x.Length; ++i) { double q = Math.Abs(x[i]) + Math.Abs(x[i - 1]) + 0.5 * Math.Abs(x[(i + 1) % x.Length]) + 0.5 * Math.Abs(x[(i + x.Length - 2) % x.Length]); if (q < best) { best = q; at = i; } }
			for (int i = 0; i < x.Length; ++i) x[i] = y[(i + at) % x.Length];
		}
		if (!loop) for (int i = 0; i < 48; ++i) { x[i] *= i / 48.0; x[x.Length - 1 - i] *= i / 48.0; }
		using (var w = new BinaryWriter(File.Create(file)))
		{
			w.Write(new char[] { 'R', 'I', 'F', 'F' }); w.Write(36 + x.Length * 2); w.Write(new char[] { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
			w.Write(16); w.Write((short)1); w.Write((short)1); w.Write(R); w.Write(R * 2); w.Write((short)2); w.Write((short)16);
			w.Write(new char[] { 'd', 'a', 't', 'a' }); w.Write(x.Length * 2);
			foreach (double v in x) { double y = v / top * peak; sum += y * y; w.Write((short)Math.Round(y * 32767)); }
		}
		int zero = 0;
		for (int i = 1; i < x.Length; ++i) if ((x[i] < 0) != (x[i - 1] < 0)) ++zero;
		return string.Format("{0,-16} {1,5:0.00} s  rms {2:0.000}  crossings {3,5:0} Hz  seam {4:0.000}", Path.GetFileNameWithoutExtension(file), x.Length / (double)R, Math.Sqrt(sum / x.Length), zero * 0.5 * R / x.Length, Math.Abs(x[0] - x[x.Length - 1]) / top);
	}

	/** Two lips that flap, and the air between them. Pitch and power over time, 0..1; a loop fits together at its ends */
	static double[] Flap(double sec, Func<double, double> pitch, Func<double, double> power, double wet, bool loop)
	{
		const int most = 4096;
		int n = (int)(sec * R), pass = loop ? 2 : 1;
		double[] o = new double[n], amp = new double[most], duty = new double[most], hiss = new double[n];
		for (int i = 0; i < most; ++i) { amp[i] = Math.Max(0.25, 1 + 0.30 * G()); duty[i] = 0.34 + 0.22 * U(); }
		for (int i = 0; i < n; ++i) hiss[i] = G();
		double total = 0;
		for (int i = 0; i < n; ++i) total += pitch(i / (double)n) / R;
		double fit = loop ? Math.Round(total) / total : 1;
		int turns = (int)Math.Round(total * fit);
		Band f1 = new Band(190, 2.6), f2 = new Band(430, 4.5), f3 = new Band(980, 5.5), f4 = new Band(2050, 5), air = new Band(2600, 0.9);
		Low body = new Low(1300), end = new Low(6500), dc = new Low(38);
		for (int p = 0; p < pass; ++p)
		{
			double ph = 0;
			for (int i = 0; i < n; ++i)
			{
				double k = i / (double)n;
				ph += pitch(k) * fit / R;
				int c = (int)ph;
				double q = ph - c;
				if (loop && turns > 0) c %= turns;
				double d = duty[c % most];
				double open = q < d ? (q < d * 0.72 ? Math.Pow(q / (d * 0.72), 1.6) : 1 - (q - d * 0.72) / (d * 0.28)) : -0.22 * Math.Exp(-(q - d) * 9), x = open * amp[c % most];
				// the shape of the mouth changes: braaap, not beep
				double turn = Math.Sin(2 * Math.PI * k * (loop ? 5 : 1.4) + 0.6), turn2 = Math.Sin(2 * Math.PI * k * (loop ? 3 : 2.3));
				if (i % 32 == 0) { f2.Set(430 * (1 + 0.28 * turn), 4.5); f3.Set(980 * (1 + 0.20 * turn2), 5.5); }
				double v = 0.75 * body.Run(x) + 1.5 * f1.Run(x) + 1.9 * f2.Run(x) + 1.35 * f3.Run(x) + 0.7 * f4.Run(x) + wet * air.Run(hiss[i]) * Math.Max(0, open);
				v = end.Run(Clip(2.6 * v * power(k)));
				v -= dc.Run(v);
				if (p == pass - 1) o[i] = v;
			}
		}
		return o;
	}
	static double Env(double k, double a, double b) { return Math.Min(1, k / a) * Math.Min(1, Math.Max(0, 1 - k) / b); }

	public static double[] FartStart(int seed)
	{
		Dice = new Random(seed);
		double b = 78 + 14 * (seed % 4), w = U() * 6, s = 0.62 + 0.10 * (seed % 3);
		return Flap(s, k => b * (0.55 + 0.95 * Math.Min(1, k / 0.16)) * (1 + 0.14 * Math.Sin(k * 17 + w) + 0.06 * Math.Sin(k * 41 + 2 * w)) * (1 - 0.22 * k), k => Env(k, 0.012, 0.30) * (1 + 0.5 * Math.Exp(-k * 14)), 1.0, false);
	}
	public static double[] FartLoop(int seed)
	{
		Dice = new Random(seed);
		double[] a = new double[24], q = new double[24];
		for (int i = 0; i < 24; ++i) { a[i] = 0.017 * G(); q[i] = 6.28 * U(); }
		return Flap(2.4, k => { double f = 1 + 0.10 * Math.Sin(2 * Math.PI * 3 * k) + 0.06 * Math.Sin(2 * Math.PI * 7 * k + 1); for (int i = 0; i < 24; ++i) f += a[i] * Math.Sin(2 * Math.PI * (i + 9) * k + q[i]); return 94 * f; }, k => 0.86 + 0.14 * Math.Sin(2 * Math.PI * 9 * k), 0.9, true);
	}
	public static double[] FartEnd(int seed)
	{
		Dice = new Random(seed);
		double b = 104 + 12 * (seed % 3);
		if (seed % 3 == 1) return Flap(0.62, k => k > 0.62 ? 210 + 520 * (k - 0.62) / 0.38 : b * Math.Pow(1 - 0.78 * Math.Min(1, k * 1.5), 0.9) + 14, k => (k < 0.55 ? 1 - 0.5 * k : 0.42 * Env((k - 0.55) / 0.45, 0.2, 0.5)) * Math.Min(1, k / 0.01), 1.2, false);
		return Flap(0.50, k => b * Math.Pow(1 - 0.78 * k, 0.9) + 14, k => Env(k, 0.01, 0.4), 1.2, false);
	}

	/** A belly that goes sideways over ice */
	public static double[] Scrape(int seed)
	{
		Dice = new Random(seed);
		int n = 2 * R;
		double[] h = new double[n], g = new double[97], o = new double[n], crack = new double[n];
		for (int i = 0; i < n; ++i) h[i] = G();
		for (int i = 0; i < g.Length; ++i) g[i] = 0.35 + 0.65 * U();
		for (int i = 0; i < 150; ++i) crack[Dice.Next(n)] += (U() < 0.5 ? -1 : 1) * (3 + 12 * U() * U());
		Band a = new Band(2500, 0.8), b = new Band(5600, 1.1), c = new Band(1050, 1.5), d = new Band(2700, 9), e = new Band(4300, 9);
		Low l = new Low(260);
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double k = i / (double)n * g.Length;
			int c0 = (int)k % g.Length;
			double q = k - Math.Floor(k), m = g[c0] * (1 - q) + g[(c0 + 1) % g.Length] * q, x = h[i];
			double y = (1.0 * a.Run(x) + 0.34 * b.Run(x) + 0.6 * c.Run(x)) * m + 0.9 * l.Run(x) + 0.5 * d.Run(crack[i]) + 0.4 * e.Run(crack[i]);
			if (p == 1) o[i] = Clip(1.2 * y);
		}
		return o;
	}

	/** So many penguins on a stand: each shouts now and then, claps with short arms, and hears itself come back from the snow */
	public static double[] Crowd(int seed)
	{
		Dice = new Random(seed);
		int n = 8 * R;
		double[] x = new double[n], o = new double[n];
		for (int v = 0; v < 260; ++v)
		{
			int at = Dice.Next(n), len = (int)(R * (0.16 + 0.55 * U() * U()));
			double f0 = 250 * Math.Pow(2, 1.35 * U()), near = Math.Pow(U(), 1.8), rough = 26 + 22 * U(), bend = 0.10 + 0.25 * U(), ph = U(), form = 0.85 + 0.4 * U(), loud = 0.10 + 0.9 * near;
			Band f1 = new Band(980 * form, 3.2), f2 = new Band(2300 * form, 4.2), f3 = new Band(3500 * form, 4);
			Low far = new Low(900 + 5200 * near);
			for (int i = 0; i < len; ++i)
			{
				double k = i / (double)len, e = Math.Min(1, k / 0.12) * Math.Pow(1 - k, 0.6), f = f0 * (1 + bend * Math.Sin(Math.PI * Math.Min(1, k * 1.25)) + 0.012 * Math.Sin(i * 2 * Math.PI * 6.5 / R));
				ph += f / R;
				ph -= Math.Floor(ph);
				double s = (2 * ph - 1) * (0.62 + 0.38 * Math.Sin(2 * Math.PI * rough * i / R));
				x[(at + i) % n] += far.Run(1.5 * f1.Run(s) + 1.1 * f2.Run(s) + 0.5 * f3.Run(s) + 0.10 * s) * e * loud;
			}
		}
		for (int v = 0; v < 900; ++v)
		{
			int at = Dice.Next(n), len = (int)(R * 0.035);
			double loud = 0.05 + 0.45 * Math.Pow(U(), 3);
			Band b = new Band(900 + 1500 * U(), 1.4);
			for (int i = 0; i < len; ++i) x[(at + i) % n] += b.Run(G()) * Math.Exp(-i / (R * 0.006)) * loud;
		}
		double[] h = new double[n];
		for (int i = 0; i < n; ++i) h[i] = G();
		Band m1 = new Band(760, 0.8), m2 = new Band(1650, 1.0);
		double top = 0;
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double k = i / (double)n, m = 0.75 + 0.18 * Math.Sin(2 * Math.PI * 2 * k) + 0.12 * Math.Sin(2 * Math.PI * 5 * k + 1), y = (0.16 * m1.Run(h[i]) + 0.08 * m2.Run(h[i])) * m;
			if (p == 1) x[i] += y;
		}
		int[] d = { 1933, 2707, 3461, 4229, 5003 }, w = new int[5];
		double[][] line = new double[5][];
		Low[] damp = new Low[5];
		for (int i = 0; i < 5; ++i) { line[i] = new double[d[i]]; damp[i] = new Low(2600); }
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double wet = 0;
			for (int j = 0; j < 5; ++j) { double y = line[j][w[j]]; wet += y * 0.2; line[j][w[j]] = x[i] + 0.70 * damp[j].Run(y); w[j] = (w[j] + 1) % d[j]; }
			if (p == 1) { o[i] = x[i] + 0.75 * wet; top = Math.Max(top, Math.Abs(o[i])); }
		}
		for (int i = 0; i < n; ++i) o[i] = Clip(2.2 * o[i] / top);
		return o;
	}

	public static double[] Beep()
	{
		int n = (int)(0.30 * R);
		double[] o = new double[n];
		for (int i = 0; i < n; ++i) { double t = i / (double)R, w = 2 * Math.PI * 523.25 * t; o[i] = (Math.Sin(w) + 0.35 * Math.Sin(2 * w) + 0.18 * Math.Sin(3 * w) + 0.06 * Math.Sin(5 * w)) * Math.Min(1, t / 0.004) * (t < 0.16 ? 1 : Math.Exp(-(t - 0.16) / 0.035)); }
		return o;
	}
	/** One octave up, and somebody has an air horn */
	public static double[] Start()
	{
		int n = (int)(1.15 * R);
		double[] o = new double[n], f = { 415.3, 523.25, 622.25, 830.6 }, ph = new double[8];
		Band a = new Band(1250, 1.2), b = new Band(2600, 1.5);
		Low l = new Low(5200);
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R, w = 2 * Math.PI * 1046.5 * t, tone = (Math.Sin(w) + 0.3 * Math.Sin(2 * w)) * Math.Min(1, t / 0.004) * Math.Exp(-Math.Max(0, t - 0.25) / 0.09), horn = 0;
			for (int j = 0; j < 8; ++j) { ph[j] += f[j / 2] * (j % 2 == 0 ? 1 : 1.006) * (1 - 0.05 * Math.Exp(-t / 0.03)) / R; ph[j] -= Math.Floor(ph[j]); horn += (2 * ph[j] - 1) * 0.12; }
			horn = l.Run(horn + 0.8 * a.Run(horn) + 0.6 * b.Run(horn)) * Math.Min(1, Math.Max(0, t - 0.03) / 0.02) * (t < 0.72 ? 1 : Math.Exp(-(t - 0.72) / 0.07));
			o[i] = 0.55 * tone + 0.8 * Clip(1.6 * horn);
		}
		return o;
	}
	/** The push after a good landing: something large goes by, and it is you */
	public static double[] Push(int seed)
	{
		Dice = new Random(seed);
		int n = (int)(0.62 * R);
		double[] o = new double[n];
		Band a = new Band(500, 1.4), b = new Band(900, 1.1);
		Low l = new Low(7000);
		double ph = 0;
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R, up = Math.Min(1, t / 0.16);
			if (i % 16 == 0) { double f = (420 + 40 * seed) * Math.Pow(8.5, Math.Pow(up, 1.4)) * (1 - 0.45 * Math.Max(0, t - 0.16)); a.Set(f, 1.6); b.Set(f * 1.9, 1.2); }
			double h = G(), e = Math.Min(1, t / 0.05) * (t < 0.15 ? 1 : Math.Exp(-(t - 0.15) / 0.12));
			ph += (44 + 95 * Math.Exp(-t / 0.045)) / R;
			o[i] = l.Run((2.2 * a.Run(h) + 1.0 * b.Run(h)) * e) + 0.95 * Math.Sin(2 * Math.PI * ph) * Math.Exp(-t / 0.11) * Math.Min(1, t / 0.003);
		}
		return o;
	}
}
"@
1..4 | ForEach-Object { [RaceNoise]::Save("$out\fart_start_$_.wav", [RaceNoise]::FartStart($_), 0.89, $false) }
1..3 | ForEach-Object { [RaceNoise]::Save("$out\fart_end_$_.wav", [RaceNoise]::FartEnd($_), 0.89, $false) }
1..3 | ForEach-Object { [RaceNoise]::Save("$out\push_$_.wav", [RaceNoise]::Push($_), 0.89, $false) }
[RaceNoise]::Save("$out\fart_loop.wav", [RaceNoise]::FartLoop(7), 0.89, $true)
[RaceNoise]::Save("$out\scrape_loop.wav", [RaceNoise]::Scrape(3), 0.89, $true)
[RaceNoise]::Save("$out\crowd_loop.wav", [RaceNoise]::Crowd(11), 0.89, $true)
[RaceNoise]::Save("$out\beep.wav", [RaceNoise]::Beep(), 0.89, $false)
[RaceNoise]::Save("$out\go.wav", [RaceNoise]::Start(), 0.89, $false)
[IO.File]::WriteAllText("$root\Art\audio\sounds.json", '{ "fart_loop": { "files": ["fart_loop.wav"], "loop": true, "bus": "world" }, "scrape_loop": { "files": ["scrape_loop.wav"], "loop": true, "bus": "world" }, "crowd_loop": { "files": ["crowd_loop.wav"], "loop": true, "bus": "world" } }')
# ---- into the list of the game: name bus volume pitch-variation range(metres, 0 = no place) loop files
$list = "$root\Content\Data\sounds.txt"
$mark = '; the race, made by Art/race/sounds.ps1'
$text = [IO.File]::ReadAllText($list).Replace("`r`n", "`n")
$i = $text.IndexOf($mark)
if ($i -ge 0) { $text = $text.Substring(0, $i) }
$lines = @($mark,
	'fart_start world 0.42 0.05 55 0 fart_start_1 fart_start_2 fart_start_3 fart_start_4',
	'fart_loop world 0.30 0 55 1 fart_loop',
	'fart_end world 0.36 0.06 45 0 fart_end_1 fart_end_2 fart_end_3',
	'push world 0.34 0.04 40 0 push_1 push_2 push_3',
	'scrape_loop world 0.24 0 40 1 scrape_loop',
	'crowd_loop world 0.40 0 190 1 crowd_loop',
	'beep ui 0.30 0 0 0 beep',
	'go ui 0.42 0 0 0 go')
[IO.File]::WriteAllText($list, $text.TrimEnd() + "`n" + ($lines -join "`n") + "`n")

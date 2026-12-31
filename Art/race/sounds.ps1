# Makes the noises of the race: beans, ice, wind, snow, things that fly past, fireworks, a crowd of penguins, the start.   Art\race\sounds.ps1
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
	/** Takes the hiss away: twelve decibels for every octave above */
	class Soft
	{
		double b, a1, a2, x1, x2, y1, y2;
		public Soft(double f) { double w = 2 * Math.PI * f / R, al = Math.Sin(w) / 1.4142, a0 = 1 + al, c = Math.Cos(w); b = (1 - c) / 2 / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0; }
		public double Run(double x) { double y = b * (x + 2 * x1 + x2) - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
	}
	static double Clip(double x) { return Math.Tanh(x); }
	/** Something that rings when it is hit: how high, and how long */
	class Ping
	{
		double a, b, g, y1, y2;
		public Ping(double f, double sec) { double w = 2 * Math.PI * f / R, r = Math.Exp(-1 / (sec * R)); a = 2 * r * Math.Cos(w); b = r * r; g = Math.Sin(w); }
		public double Run(double x) { double y = a * y1 - b * y2 + x * g; y2 = y1; y1 = y; return y; }
	}
	static double[] Hiss(int n) { double[] h = new double[n]; for (int i = 0; i < n; ++i) h[i] = G(); return h; }
	/** A line without beginning or end that wanders between two values, n times from here to there */
	static Func<double, double> Ring(int n, double lo, double hi)
	{
		double[] g = new double[n];
		for (int i = 0; i < n; ++i) g[i] = lo + (hi - lo) * U();
		return k => { k = (k - Math.Floor(k)) * n; int a = (int)k % n; double q = k - Math.Floor(k); q = q * q * (3 - 2 * q); return g[a] * (1 - q) + g[(a + 1) % n] * q; };
	}
	/** What the mountains send back */
	static double[] Space(double[] x, double wet, double keep, double damp, double more)
	{
		int[] d = { 1933, 2707, 3461, 4229, 5003, 6121 };
		int n = x.Length + (int)(more * R);
		double[] o = new double[n];
		double[][] line = new double[d.Length][];
		int[] w = new int[d.Length];
		Low[] l = new Low[d.Length];
		for (int j = 0; j < d.Length; ++j) { line[j] = new double[d[j]]; l[j] = new Low(damp); }
		for (int i = 0; i < n; ++i)
		{
			double v = i < x.Length ? x[i] : 0, sum = 0;
			for (int j = 0; j < d.Length; ++j) { double y = line[j][w[j]]; sum += y / d.Length; line[j][w[j]] = v + keep * l[j].Run(y); w[j] = (w[j] + 1) % d[j]; }
			o[i] = v + wet * sum;
		}
		int end = (int)(0.25 * R);
		for (int i = 0; i < end; ++i) o[n - 1 - i] *= i / (double)end;
		return o;
	}
	// ---- how loud something is to an ear (ITU-R BS.1770): its loudest 400 ms
	public static double Loud(double[] x, double peak)
	{
		double top = 1e-9;
		foreach (double v in x) top = Math.Max(top, Math.Abs(v));
		double k = Math.Tan(Math.PI * 1681.974450955533 / R), q = 0.7071752369554196, vh = Math.Pow(10, 3.999843853973347 / 20), vb = Math.Pow(vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
		double[] s = { (vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 };
		k = Math.Tan(Math.PI * 38.13547087602444 / R); q = 0.5003270373238773; a0 = 1 + k / q + k * k;
		double h1 = 2 * (k * k - 1) / a0, h2 = (1 - k / q + k * k) / a0, a1 = 0, a2 = 0, b1 = 0, b2 = 0;
		int hop = R / 10;
		double[] sum = new double[x.Length / hop + 4];
		for (int i = 0; i < x.Length; ++i)
		{
			double w = x[i] / top * peak - s[3] * a1 - s[4] * a2, y = s[0] * w + s[1] * a1 + s[2] * a2; a2 = a1; a1 = w;
			double v = y - h1 * b1 - h2 * b2, z = v - 2 * b1 + b2; b2 = b1; b1 = v;
			sum[i / hop] += z * z / hop;
		}
		double best = 0;
		for (int i = 0; i + 4 <= sum.Length; ++i) best = Math.Max(best, (sum[i] + sum[i + 1] + sum[i + 2] + sum[i + 3]) / 4);
		return -0.691 + 10 * Math.Log10(best + 1e-12);
	}

	/** Name of a group of files: the loudness of the loudest of them */
	public static Dictionary<string, double> Heard = new Dictionary<string, double>();
	public static string Save(string file, double[] x, double peak, bool loop)
	{
		string group = Path.GetFileNameWithoutExtension(file).TrimEnd('0', '1', '2', '3', '4', '5', '6', '7', '8', '9').TrimEnd('_');
		double loud = Loud(x, peak);
		if (!Heard.ContainsKey(group) || Heard[group] < loud) Heard[group] = loud;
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
		return string.Format("{0,-16} {1,5:0.00} s  rms {2:0.000}  {5,6:0.0} LUFS  crossings {3,5:0} Hz  seam {4:0.000}", Path.GetFileNameWithoutExtension(file), x.Length / (double)R, Math.Sqrt(sum / x.Length), zero * 0.5 * R / x.Length, Math.Abs(x[0] - x[x.Length - 1]) / top, loud);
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

	/** A belly on ice, faster than any belly should be: air and grains, and the bumps go through the whole body */
	public static double[] Glide(int seed)
	{
		Dice = new Random(seed);
		int n = 4 * R;
		double[] h = Hiss(n), h2 = Hiss(n), tick = new double[n], o = new double[n];
		for (int i = 0; i < 240; ++i) tick[Dice.Next(n)] += (U() < 0.5 ? -1 : 1) * (1 + 6 * U() * U() * U());
		Func<double, double> grain = Ring(4 * 29, 0.74, 1.26), slow = Ring(9, 0.85, 1.15), bump = Ring(4 * 13, 0.35, 1.65);
		Band a = new Band(1150, 0.6), b = new Band(2700, 0.8), c = new Band(560, 0.8), d = new Band(2500, 5), e = new Band(3700, 6), r = new Band(105, 0.9);
		Soft top = new Soft(2500);
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double k = i / (double)n, x = h[i];
			double y = (a.Run(x) + 0.26 * b.Run(x) + 0.7 * c.Run(x)) * grain(k) * slow(k) + 0.32 * d.Run(tick[i]) + 0.18 * e.Run(tick[i]) + 2.6 * r.Run(h2[i]) * bump(k);
			y = top.Run(y);
			if (p == 1) o[i] = Clip(1.1 * y);
		}
		return o;
	}

	/** The air at two hundred kilometres an hour, as heard by somebody without a windscreen */
	public static double[] Rush(int seed)
	{
		Dice = new Random(seed);
		int n = 6 * R;
		double[] h = Hiss(n), h2 = Hiss(n), o = new double[n];
		Func<double, double> gust = Ring(6 * 5, 0.6, 1.4), howl = Ring(6 * 2, 0.8, 1.3), thin = Ring(6 * 9, 0.5, 1.5), shake = Ring(6 * 17, 0.7, 1.3);
		Band a = new Band(300, 0.7), b = new Band(780, 1.3), c = new Band(2100, 0.7), l = new Band(90, 0.8);
		Soft top = new Soft(1250);
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double k = i / (double)n, x = h[i];
			if (i % 32 == 0) { a.Set(300 * howl(k), 0.7); b.Set(780 * howl(k + 0.37), 1.3); }
			double y = (1.6 * a.Run(x) + 0.75 * b.Run(x)) * gust(k) * shake(k) + 0.15 * c.Run(x) * thin(k) + 1.3 * l.Run(h2[i]) * shake(k + 0.21);
			y = top.Run(y);
			if (p == 1) o[i] = Clip(1.4 * y);
		}
		return o;
	}

	/** On the edge of the belly: it bites, lets go and bites again, sixty times a second */
	public static double[] Carve(int seed)
	{
		Dice = new Random(seed);
		int n = 3 * R, many = 3 * 58;
		double[] h = Hiss(n), h2 = Hiss(n), bite = new double[n], o = new double[n];
		for (int j = 0; j < many; ++j)
		{
			int at = (int)((j + 0.5 * U()) * n / many);
			double loud = 0.45 + 0.9 * U();
			for (int i = 0; i < 0.03 * R; ++i) { int q = (at + i) % n; bite[q] = Math.Max(bite[q], loud * Math.Min(1, i / (0.0012 * R)) * Math.Exp(-i / (0.0075 * R))); }
		}
		Func<double, double> grain = Ring(3 * 37, 0.7, 1.3), slow = Ring(7, 0.85, 1.15);
		Band a = new Band(1350, 0.9), b = new Band(820, 1.2), c = new Band(2600, 1.0), d = new Band(330, 1.2);
		Soft top = new Soft(3300);
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double k = i / (double)n, x = h[i], m = 0.36 + 0.80 * bite[i];
			double y = (a.Run(x) + 0.75 * b.Run(x) + 0.22 * c.Run(x)) * m * grain(k) * slow(k) + 1.1 * d.Run(h2[i]) * (0.4 + 0.7 * bite[i]);
			y = top.Run(y);
			if (p == 1) o[i] = Clip(1.5 * y);
		}
		return o;
	}

	/** Along the boards: they are hollow, and every screw has something to say */
	public static double[] Scrape(int seed)
	{
		Dice = new Random(seed);
		int n = 3 * R;
		double[] hit = new double[n], h = Hiss(n), o = new double[n], env = new double[n];
		for (double at = 0; at < n; at += R / (20 + 26 * U()))
		{
			double loud = 0.25 + 1.0 * U() * U();
			for (int i = 0; i < 0.0016 * R; ++i) hit[((int)at + i) % n] += loud * (2 * U() - 1);
			for (int i = 0; i < 0.05 * R; ++i) { int q = ((int)at + i) % n; env[q] = Math.Max(env[q], loud * Math.Exp(-i / (0.012 * R))); }
		}
		double[] f = { 168, 287, 432, 641, 905, 1340, 2010 }, s = { 0.060, 0.052, 0.040, 0.030, 0.022, 0.014, 0.008 }, g = { 0.8, 1.0, 0.95, 0.75, 0.55, 0.36, 0.18 };
		Ping[] m = new Ping[f.Length];
		for (int j = 0; j < f.Length; ++j) m[j] = new Ping(f[j], s[j]);
		Func<double, double> slow = Ring(3 * 7, 0.7, 1.3);
		Band a = new Band(720, 0.8), b = new Band(1700, 1.0);
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double y = 0, k = i / (double)n;
			for (int j = 0; j < f.Length; ++j) y += 0.16 * g[j] * m[j].Run(hit[i]);
			y += (0.9 * a.Run(h[i]) + 0.35 * b.Run(h[i])) * (0.35 + 0.8 * env[i]) * slow(k);
			if (p == 1) o[i] = Clip(1.5 * y);
		}
		return o;
	}

	/** Soft snow that is asked to stop two hundred pounds of penguin */
	public static double[] Snow(int seed)
	{
		Dice = new Random(seed);
		int n = 3 * R;
		double[] h = Hiss(n), o = new double[n], crunch = new double[n];
		for (int j = 0; j < 800; ++j)
		{
			int at = Dice.Next(n), len = (int)(R * (0.004 + 0.009 * U()));
			double loud = 0.15 + 1.6 * Math.Pow(U(), 3);
			Band b = new Band(420 + 900 * U(), 1.6);
			for (int i = 0; i < len * 3; ++i) crunch[(at + i) % n] += b.Run(i < len ? G() : 0) * loud;
		}
		Func<double, double> slow = Ring(3 * 9, 0.65, 1.35);
		Band a = new Band(380, 0.6), c = new Band(1050, 0.8);
		Soft top = new Soft(1500);
		for (int p = 0; p < 2; ++p) for (int i = 0; i < n; ++i)
		{
			double y = (1.2 * a.Run(h[i]) + 0.28 * c.Run(h[i])) * slow(i / (double)n) + 0.75 * crunch[i];
			y = top.Run(y);
			if (p == 1) o[i] = Clip(1.4 * y);
		}
		return o;
	}

	/** The belly lets go of its edge: everything it has wound up goes forward, and a few crystals ring */
	public static double[] Swish(int seed)
	{
		Dice = new Random(seed);
		int n = (int)(0.62 * R);
		double[] o = new double[n];
		Band a = new Band(500, 1.3), b = new Band(1000, 1.2);
		double[] f = { 1318.5, 1568.0, 1975.5, 2637.0 };
		Low top = new Low(5200);
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R, up = Math.Min(1, t / 0.24);
			if (i % 16 == 0) { double c = (430 + 50 * seed) * Math.Pow(6.2, up); a.Set(c, 1.3); b.Set(c * 1.8, 1.2); }
			double e = Math.Min(1, t / 0.05) * (t < 0.12 ? 1 : Math.Exp(-(t - 0.12) / 0.10)), y = (2.0 * a.Run(G()) + 0.6 * b.Run(G())) * e;
			for (int j = 0; j < f.Length; ++j) { double q = t - 0.07 - 0.045 * j; if (q > 0) y += 0.15 * Math.Sin(2 * Math.PI * f[j] * (1 + 0.003 * seed) * q) * Math.Exp(-q / 0.085) * Math.Min(1, q / 0.002); }
			o[i] = top.Run(y) + 0.5 * Math.Sin(2 * Math.PI * (60 + 90 * Math.Exp(-t / 0.05)) * t) * Math.Exp(-t / 0.09) * Math.Min(1, t / 0.004);
		}
		return o;
	}

	/** Something stood there. Now it does not, or only behind you */
	public static double[] Pass(int seed)
	{
		Dice = new Random(seed);
		int n = (int)(0.46 * R);
		double[] o = new double[n];
		double at = 0.10, hi = 1150 + 220 * (seed % 3), lo = 430 + 60 * (seed % 2);
		Band a = new Band(hi, 1.0), b = new Band(hi * 2, 1.0);
		Soft top = new Soft(2000);
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R - at, by = 0.5 + 0.5 * Math.Tanh(t / 0.032), e = t < 0 ? Math.Exp(t / 0.030) : Math.Exp(-t / (0.060 + 0.012 * (seed % 4)));
			if (i % 16 == 0) { double f = hi * (1 - by) + lo * by; a.Set(f, 1.0); b.Set(f * 2.1, 1.0); }
			double h = G();
			o[i] = top.Run((1.6 * a.Run(h) + 0.45 * b.Run(h)) * e) + 0.45 * Math.Sin(2 * Math.PI * 82 * t) * (t < 0 ? Math.Exp(t / 0.02) : Math.Exp(-t / 0.05));
		}
		return o;
	}

	/** Up it goes */
	public static double[] Rocket(int seed)
	{
		Dice = new Random(seed);
		int n = (int)(1.25 * R);
		double[] o = new double[n];
		Band a = new Band(1500, 0.8), b = new Band(480, 0.9);
		Soft top = new Soft(2600);
		double ph = 0;
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R, k = t / 1.25, f = (760 + 90 * seed) * Math.Pow(2.5, k) * (1 + 0.012 * Math.Sin(2 * Math.PI * 23 * t));
			ph += f / R;
			double e = Math.Min(1, t / 0.03) * Math.Pow(1 - k, 0.8), h = G();
			o[i] = 0.30 * Math.Sin(2 * Math.PI * ph) * e * Math.Min(1, t / 0.2) + top.Run((1.1 * a.Run(h) + 0.9 * b.Run(h)) * e * (0.6 + 1.2 * Math.Exp(-t / 0.10)));
		}
		return o;
	}
	/** And there it is. Some of them crackle */
	public static double[] Firework(int seed)
	{
		Dice = new Random(seed);
		int n = (int)(1.9 * R);
		double[] o = new double[n];
		Band a = new Band(520, 0.6), b = new Band(1300, 0.8);
		Soft top = new Soft(1900);
		double ph = 0;
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R, h = G();
			if (i % 16 == 0) { a.Set(180 + 520 * Math.Exp(-t / 0.09), 0.6); b.Set(500 + 1300 * Math.Exp(-t / 0.05), 0.8); }
			ph += (44 + 70 * Math.Exp(-t / 0.05)) / R;
			o[i] = top.Run((3.0 * a.Run(h) + 1.2 * b.Run(h)) * Math.Exp(-t / 0.15) * Math.Min(1, t / 0.001)) + 0.8 * Math.Sin(2 * Math.PI * ph) * Math.Exp(-t / 0.17) * Math.Min(1, t / 0.002);
		}
		if (seed % 2 == 0) for (int j = 0; j < 120; ++j)
		{
			int at = (int)(R * (0.16 + 1.3 * Math.Pow(U(), 1.3)));
			double loud = 0.10 + 0.34 * U() * U();
			Band c = new Band(1900 + 2600 * U(), 2.2);
			for (int i = 0; i < 0.012 * R && at + i < n; ++i) o[at + i] += c.Run(i < 0.0015 * R ? G() * 2.2 : 0) * loud * 3;
		}
		return Space(o, 0.85, 0.80, 1500, 1.3);
	}

	/** A cannon full of paper: a cork, a breath, and then it rains */
	public static double[] Popper(int seed)
	{
		Dice = new Random(seed);
		int n = (int)(1.3 * R);
		double[] o = new double[n];
		Band a = new Band(1100 + 300 * U(), 0.9), hiss = new Band(4300 + 900 * U(), 0.7);
		double ph = 0, f0 = 330 + 90 * U(), flut = 0;
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R, h = G();
			ph += (120 + f0 * Math.Exp(-t / 0.018)) / R;
			if (i % 400 == 0) flut = 0.35 + 0.65 * U();
			o[i] = 0.9 * Math.Sin(2 * Math.PI * ph) * Math.Exp(-t / 0.045) * Math.Min(1, t / 0.001)
				+ 2.2 * a.Run(h) * Math.Exp(-t / 0.032) * Math.Min(1, t / 0.0006)
				+ 0.34 * hiss.Run(h) * flut * Math.Min(1, t / 0.05) * Math.Exp(-t / 0.36);
		}
		return Space(o, 0.30, 0.45, 2600, 0.7);
	}

	/** They have seen something they like */
	public static double[] Cheer(int seed)
	{
		Dice = new Random(seed);
		int n = (int)(2.6 * R);
		double[] x = new double[n];
		for (int v = 0; v < 210; ++v)
		{
			double t0 = 0.55 * U() * U(), sec = 0.7 + 1.2 * U(), f0 = 260 * Math.Pow(2, 1.15 * U()), near = Math.Pow(U(), 1.6), rough = 24 + 20 * U(), ph = U(), form = 0.85 + 0.4 * U(), loud = 0.12 + 0.9 * near, up = 0.18 + 0.30 * U();
			int at = (int)(t0 * R), len = Math.Min(n - at, (int)(sec * R));
			Band f1 = new Band(950 * form, 3.0), f2 = new Band(2150 * form, 4.0);
			Low far = new Low(900 + 4200 * near);
			for (int i = 0; i < len; ++i)
			{
				double k = i / (double)len, e = Math.Min(1, k / 0.10) * Math.Pow(1 - k, 0.8);
				ph += f0 * (1 + up * Math.Sin(Math.PI * Math.Min(1, k * 1.1)) + 0.015 * Math.Sin(2 * Math.PI * 6 * i / R)) / R;
				ph -= Math.Floor(ph);
				double s = (2 * ph - 1) * (0.66 + 0.34 * Math.Sin(2 * Math.PI * rough * i / R));
				x[at + i] += far.Run(1.6 * f1.Run(s) + 0.9 * f2.Run(s) + 0.14 * s) * e * loud;
			}
		}
		for (int v = 0; v < 420; ++v)
		{
			int at = (int)(n * Math.Pow(U(), 0.8) * 0.95), len = (int)(R * 0.035);
			double loud = 0.10 + 0.7 * Math.Pow(U(), 3);
			Band b = new Band(850 + 1200 * U(), 1.4);
			for (int i = 0; i < len && at + i < n; ++i) x[at + i] += b.Run(G()) * Math.Exp(-i / (R * 0.006)) * loud * Math.Min(1, (n - at) / (0.8 * R));
		}
		double top = 0;
		double[] o = Space(x, 0.7, 0.70, 2400, 0.9);
		foreach (double v in o) top = Math.Max(top, Math.Abs(v));
		for (int i = 0; i < o.Length; ++i) o[i] = Clip(2.0 * o[i] / top);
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
		Band a = new Band(300, 1.4), b = new Band(600, 1.1);
		Soft l = new Soft(3000);
		double ph = 0;
		for (int i = 0; i < n; ++i)
		{
			double t = i / (double)R, up = Math.Min(1, t / 0.17);
			if (i % 16 == 0) { double f = (270 + 30 * seed) * Math.Pow(6.0, Math.Pow(up, 1.4)) * (1 - 0.45 * Math.Max(0, t - 0.17)); a.Set(f, 1.5); b.Set(f * 1.9, 1.2); }
			double h = G(), e = Math.Min(1, t / 0.05) * (t < 0.15 ? 1 : Math.Exp(-(t - 0.15) / 0.12));
			ph += (44 + 95 * Math.Exp(-t / 0.045)) / R;
			o[i] = l.Run((2.2 * a.Run(h) + 0.7 * b.Run(h)) * e) + 0.9 * Math.Sin(2 * Math.PI * ph) * Math.Exp(-t / 0.11) * Math.Min(1, t / 0.003);
		}
		return o;
	}
}
"@
1..4 | ForEach-Object { [RaceNoise]::Save("$out\fart_start_$_.wav", [RaceNoise]::FartStart($_), 0.89, $false) }
1..3 | ForEach-Object { [RaceNoise]::Save("$out\fart_end_$_.wav", [RaceNoise]::FartEnd($_), 0.89, $false) }
1..3 | ForEach-Object { [RaceNoise]::Save("$out\push_$_.wav", [RaceNoise]::Push($_), 0.89, $false) }
1..3 | ForEach-Object { [RaceNoise]::Save("$out\swish_$_.wav", [RaceNoise]::Swish($_), 0.89, $false) }
1..5 | ForEach-Object { [RaceNoise]::Save("$out\pass_$_.wav", [RaceNoise]::Pass($_), 0.89, $false) }
1..2 | ForEach-Object { [RaceNoise]::Save("$out\rocket_$_.wav", [RaceNoise]::Rocket($_), 0.89, $false) }
1..4 | ForEach-Object { [RaceNoise]::Save("$out\firework_$_.wav", [RaceNoise]::Firework($_), 0.89, $false) }
	1..3 | ForEach-Object { [RaceNoise]::Save("$out\popper_$_.wav", [RaceNoise]::Popper($_), 0.89, $false) }
1..2 | ForEach-Object { [RaceNoise]::Save("$out\cheer_$_.wav", [RaceNoise]::Cheer($_), 0.89, $false) }
[RaceNoise]::Save("$out\fart_loop.wav", [RaceNoise]::FartLoop(7), 0.89, $true)
[RaceNoise]::Save("$out\glide_loop.wav", [RaceNoise]::Glide(5), 0.89, $true)
[RaceNoise]::Save("$out\rush_loop.wav", [RaceNoise]::Rush(2), 0.89, $true)
[RaceNoise]::Save("$out\carve_loop.wav", [RaceNoise]::Carve(9), 0.89, $true)
[RaceNoise]::Save("$out\scrape_loop.wav", [RaceNoise]::Scrape(3), 0.89, $true)
[RaceNoise]::Save("$out\snow_loop.wav", [RaceNoise]::Snow(4), 0.89, $true)
[RaceNoise]::Save("$out\crowd_loop.wav", [RaceNoise]::Crowd(11), 0.89, $true)
[RaceNoise]::Save("$out\beep.wav", [RaceNoise]::Beep(), 0.89, $false)
[RaceNoise]::Save("$out\go.wav", [RaceNoise]::Start(), 0.89, $false)
$loops = 'fart_loop', 'glide_loop', 'rush_loop', 'carve_loop', 'scrape_loop', 'snow_loop', 'crowd_loop'
[IO.File]::WriteAllText("$root\Art\audio\sounds.json", '{ ' + (($loops | ForEach-Object { "`"$_`": { `"files`": [`"$_.wav`"], `"loop`": true, `"bus`": `"world`" }" }) -join ', ') + ' }')
# ---- into the list of the game: name bus volume pitch-variation range(metres, 0 = no place) loop files
$list = "$root\Content\Data\sounds.txt"
$mark = '; the race, made by Art/race/sounds.ps1'
$text = [IO.File]::ReadAllText($list).Replace("`r`n", "`n")
$i = $text.IndexOf($mark)
if ($i -ge 0) { $text = $text.Substring(0, $i) }
# How loud each of them should be when somebody plays with the usual settings, in LUFS. The music has about -20, so nothing that lasts comes near it
$usual = @{ world = 1.176; voice = 1.176; ui = 1.176 * 0.49 * 1.6 }
$inv = [Globalization.CultureInfo]::InvariantCulture
function Line([string]$Name, [string]$Bus, [double]$Want, [string]$Vary, [int]$Range, [int]$Many, [bool]$Loop) {
	$v = [Math]::Pow(10, ($Want - [RaceNoise]::Heard[$Name]) / 20) / $usual[$Bus]
	$files = if ($Many -gt 1) { (1..$Many | ForEach-Object { "${Name}_$_" }) -join ' ' } elseif ($Loop) { $Name } else { $Name }
	"$Name $Bus $($v.ToString('0.000', $inv)) $Vary $Range $([int]$Loop) $files"
}
$lines = @($mark,
	(Line fart_start world -16.5 0.05 55 4 $false),
	(Line fart_loop world -18.5 0 55 1 $true),
	(Line fart_end world -18 0.06 45 3 $false),
	(Line push world -21.5 0.04 40 3 $false),
	(Line swish world -19 0.04 40 3 $false),
	(Line pass world -20 0.08 45 5 $false),
	(Line glide_loop world -23 0 40 1 $true),
	(Line rush_loop world -19.5 0 40 1 $true),
	(Line carve_loop world -22.5 0 40 1 $true),
	(Line scrape_loop world -21 0 40 1 $true),
	(Line snow_loop world -22.5 0 40 1 $true),
	(Line crowd_loop world -18 0 190 1 $true),
	(Line cheer world -18 0.03 200 2 $false),
	(Line rocket world -21 0.06 320 2 $false),
	(Line firework world -14.5 0.06 900 4 $false),
	(Line popper world -20 0.08 120 3 $false),
	(Line beep ui -21 0 0 1 $false),
	(Line go ui -18 0 0 1 $false),
	# penguins have something to say, and landings weigh something: louder than in the other game
	'squawk voice 0.42 0.05 70 0 squawk_1 squawk_2 squawk_3 squawk_4 squawk_5 squawk_6 squawk_7 squawk_8',
	'land_hard world 0.75 0.06 35 0 land_hard_1 land_hard_2 land_hard_3 land_hard_4',
	'land_soft world 0.42 0.07 20 0 land_soft_1 land_soft_2 land_soft_3 land_soft_4 land_soft_5',
	'jump world 0.24 0.07 16 0 jump_1 jump_2 jump_3 jump_4 jump_5')
[IO.File]::WriteAllText($list, $text.TrimEnd() + "`n" + ($lines -join "`n") + "`n")

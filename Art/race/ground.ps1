# Makes the two pictures the ground is made of. Both can be laid side by side without a seam.
#   Art\textures\T_lake_m.png    r: cracks, g: milky veins, b: bubbles that got stuck on their way up
#   Art\textures\T_drift_m.png   rg: which way the snow leans after the wind has worked on it, b: how high it lies
# Afterwards: Tools\assets.ps1 tex -Name T_lake_m   and   Tools\assets.ps1 tex -Name T_drift_m
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Imaging; using System.Runtime.InteropServices; using System.Threading.Tasks;
public static class Ground
{
	const int N = 1024;
	static uint Hash(int x, int y, int s) { uint h = (uint)(x * 374761393 + y * 668265263 + s * 1274126177); h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; h = (h ^ (h >> 11)) * 2654435761u; return h ^ (h >> 15); }
	static double Slope(int x, int y, int s, double dx, double dy) { double a = Hash(x, y, s) * (Math.PI * 2.0 / 4294967296.0); return Math.Cos(a) * dx + Math.Sin(a) * dy; }
	static double Fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }
	static int Mod(int a, int m) { a %= m; return a < 0 ? a + m : a; }
	/** Smooth noise that repeats after px, py cells. About -0.7..0.7 */
	static double Perlin(double x, double y, int px, int py, int s)
	{
		int xi = (int)Math.Floor(x), yi = (int)Math.Floor(y);
		double fx = x - xi, fy = y - yi, u = Fade(fx), v = Fade(fy);
		int x0 = Mod(xi, px), x1 = Mod(xi + 1, px), y0 = Mod(yi, py), y1 = Mod(yi + 1, py);
		double a = Slope(x0, y0, s, fx, fy), b = Slope(x1, y0, s, fx - 1, fy), c = Slope(x0, y1, s, fx, fy - 1), d = Slope(x1, y1, s, fx - 1, fy - 1);
		return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
	}
	static double Fbm(double x, double y, int px, int py, int oct, int s) { double r = 0, k = 0.5; for (int i = 0; i < oct; ++i) { r += Perlin(x * px, y * py, px, py, s + i * 17) * k; px *= 2; py *= 2; k *= 0.5; } return r; }
	static double Ridge(double x, double y, int px, int py, int oct, int s) { double r = 0, k = 0.5, w = 1; for (int i = 0; i < oct; ++i) { double q = 1.0 - Math.Abs(Perlin(x * px, y * py, px, py, s + i * 23)) * 1.9; q = Math.Max(0, q); q *= q; r += q * k * w; w = Math.Min(1, q * 1.4); px *= 2; py *= 2; k *= 0.5; } return r; }
	static double Clamp(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
	static double Smooth(double a, double b, double x) { x = Clamp((x - a) / (b - a)); return x * x * (3 - 2 * x); }

	static void Line(Graphics g, Pen p, double x0, double y0, double x1, double y1)
	{
		// what leaves on one side comes back on the other
		for (int a = -1; a <= 1; ++a) for (int b = -1; b <= 1; ++b)
		{
			float X0 = (float)(Mod2(x0) + a * N), Y0 = (float)(Mod2(y0) + b * N), X1 = X0 + (float)(x1 - x0), Y1 = Y0 + (float)(y1 - y0);
			if (Math.Max(X0, X1) < -8 || Math.Max(Y0, Y1) < -8 || Math.Min(X0, X1) > N + 8 || Math.Min(Y0, Y1) > N + 8) continue;
			g.DrawLine(p, X0, Y0, X1, Y1);
		}
	}
	static double Mod2(double a) { a %= N; return a < 0 ? a + N : a; }
	static void Crack(Graphics g, Random r, double x, double y, double dir, double len, double width, double light, int depth)
	{
		double bend = (r.NextDouble() - 0.5) * 0.0036, all = len;
		for (double s = 0; s < len; s += 5)
		{
			if (r.NextDouble() < 0.018) dir += (r.NextDouble() - 0.5) * 1.0;
			dir += bend * 5 + (r.NextDouble() - 0.5) * 0.075;
			double k = Math.Sqrt(Math.Max(0, 1 - s / all)) * Math.Min(1, 0.35 + s / 60.0), nx = x + Math.Cos(dir) * 5, ny = y + Math.Sin(dir) * 5;
			int a = (int)(255 * Clamp(light * k * (0.75 + 0.5 * r.NextDouble())));
			using (Pen p = new Pen(Color.FromArgb(a, 255, 255, 255), (float)Math.Max(0.7, width * k))) { p.StartCap = LineCap.Round; p.EndCap = LineCap.Round; Line(g, p, x, y, nx, ny); }
			x = nx; y = ny;
			if (depth < 3 && r.NextDouble() < 0.020) Crack(g, r, x, y, dir + (r.NextDouble() < 0.5 ? -1 : 1) * (0.45 + 0.9 * r.NextDouble()), len * (0.15 + 0.35 * r.NextDouble()), width * 0.62, light * 0.72, depth + 1);
		}
	}
	static float[] Drawn(Action<Graphics> what)
	{
		using (Bitmap b = new Bitmap(N, N, PixelFormat.Format32bppArgb))
		{
			using (Graphics g = Graphics.FromImage(b)) { g.Clear(Color.Black); g.SmoothingMode = SmoothingMode.AntiAlias; what(g); }
			byte[] raw = Raw(b);
			float[] o = new float[N * N];
			for (int i = 0; i < o.Length; ++i) o[i] = raw[i * 4] / 255f;
			return o;
		}
	}
	static byte[] Raw(Bitmap b) { BitmapData d = b.LockBits(new Rectangle(0, 0, N, N), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb); byte[] raw = new byte[N * N * 4]; Marshal.Copy(d.Scan0, raw, 0, raw.Length); b.UnlockBits(d); return raw; }
	static void Save(string path, Func<int, int, double[]> of)
	{
		byte[] raw = new byte[N * N * 4];
		Parallel.For(0, N, y => { for (int x = 0; x < N; ++x) { double[] c = of(x, y); int i = (y * N + x) * 4; raw[i + 2] = (byte)(Clamp(c[0]) * 255 + 0.5); raw[i + 1] = (byte)(Clamp(c[1]) * 255 + 0.5); raw[i] = (byte)(Clamp(c[2]) * 255 + 0.5); raw[i + 3] = 255; } });
		using (Bitmap b = new Bitmap(N, N, PixelFormat.Format32bppArgb)) { BitmapData d = b.LockBits(new Rectangle(0, 0, N, N), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb); Marshal.Copy(raw, 0, d.Scan0, raw.Length); b.UnlockBits(d); b.Save(path, ImageFormat.Png); }
	}
	public static void Lake(string path)
	{
		Random r = new Random(7);
		float[] cracks = Drawn(g =>
		{
			for (int i = 0; i < 9; ++i) Crack(g, r, r.NextDouble() * N, r.NextDouble() * N, r.NextDouble() * 6.28, 500 + 900 * r.NextDouble(), 2.6 + 1.6 * r.NextDouble(), 0.95, 0);
			for (int i = 0; i < 26; ++i) Crack(g, r, r.NextDouble() * N, r.NextDouble() * N, r.NextDouble() * 6.28, 120 + 320 * r.NextDouble(), 1.3, 0.55, 1);
			// somebody has fallen here before: stars
			for (int i = 0; i < 4; ++i) { double x = r.NextDouble() * N, y = r.NextDouble() * N, a = r.NextDouble() * 6.28; int n = 6 + r.Next(5); for (int k = 0; k < n; ++k) Crack(g, r, x, y, a + k * 6.283 / n + (r.NextDouble() - 0.5) * 0.5, 40 + 110 * r.NextDouble(), 1.7, 0.85, 2); }
		});
		float[] bubbles = Drawn(g =>
		{
			for (int c = 0; c < 34; ++c)
			{
				double cx = r.NextDouble() * N, cy = r.NextDouble() * N, wide = 14 + 60 * r.NextDouble();
				int n = 5 + r.Next(26);
				for (int k = 0; k < n; ++k)
				{
					double a = r.NextDouble() * 6.283, d = wide * Math.Sqrt(r.NextDouble()), q = 1.0 + 7.0 * Math.Pow(r.NextDouble(), 2.6);
					double x = cx + Math.Cos(a) * d, y = cy + Math.Sin(a) * d * 0.8;
					for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j)
					{
						RectangleF e = new RectangleF((float)(Mod2(x) + i * N - q), (float)(Mod2(y) + j * N - q * 0.9), (float)(q * 2), (float)(q * 1.8));
						using (Brush b = new SolidBrush(Color.FromArgb(120 + r.Next(110), 255, 255, 255))) g.FillEllipse(b, e);
						if (q > 3) using (Pen p = new Pen(Color.FromArgb(230, 255, 255, 255), 1.1f)) g.DrawEllipse(p, e);
					}
				}
			}
		});
		Save(path, (x, y) =>
		{
			double u = x / (double)N, v = y / (double)N, wx = Fbm(u, v, 3, 3, 4, 100) * 0.16, wy = Fbm(u, v, 3, 3, 4, 200) * 0.16;
			double veins = Ridge(u + wx, v + wy, 4, 4, 5, 300), fog = 0.5 + Fbm(u + wy, v + wx, 3, 3, 5, 400) * 1.3;
			return new double[] { cracks[y * N + x], Clamp(veins * 0.72 * Smooth(0.25, 0.85, fog) + 0.34 * Smooth(0.45, 1.0, fog)), bubbles[y * N + x] };
		});
	}
	public static void Drift(string path)
	{
		double[] h = new double[N * N];
		Parallel.For(0, N, y =>
		{
			for (int x = 0; x < N; ++x)
			{
				double u = x / (double)N, v = y / (double)N, wx = Fbm(u, v, 3, 4, 3, 10) * 0.10, wy = Fbm(u, v, 3, 4, 3, 20) * 0.10;
				// long backs that follow the wind (x), with a sharp nose; ripples across; a little of everything
				double backs = Ridge(u + wx, v + wy, 3, 11, 4, 30), soft = Fbm(u, v, 4, 6, 4, 50), rip = Math.Sin((u * 38 + Fbm(u, v, 5, 5, 4, 60) * 5.5) * 6.28318);
				double where = Smooth(-0.10, 0.25, Fbm(u, v, 4, 4, 2, 70));
				h[y * N + x] = backs * 0.55 + soft * 0.60 + (0.5 + 0.5 * rip) * 0.055 * where + Fbm(u, v, 40, 40, 3, 80) * 0.035;
			}
		});
		double lo = 1e9, hi = -1e9;
		foreach (double q in h) { lo = Math.Min(lo, q); hi = Math.Max(hi, q); }
		Save(path, (x, y) =>
		{
			double dx = h[y * N + (x + 1) % N] - h[y * N + (x + N - 1) % N], dy = h[((y + 1) % N) * N + x] - h[((y + N - 1) % N) * N + x];
			return new double[] { 0.5 - dx * 13.0, 0.5 - dy * 13.0, (h[y * N + x] - lo) / (hi - lo) };
		});
	}
}
"@
$sw = [Diagnostics.Stopwatch]::StartNew()
[Ground]::Lake("$root\Art\textures\T_lake_m.png")
[Ground]::Drift("$root\Art\textures\T_drift_m.png")
"two pictures after $([Math]::Round($sw.Elapsed.TotalSeconds, 1)) s"
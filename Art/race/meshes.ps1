# Makes the simple models that stand around a circuit by the hundred: four snowy pines, stones, spikes of ice and crystals, what grows
# at the bottom of the sea, and a penguin that has bought a ticket.
# Written: Art\meshes\*.tipm, only those that have changed. Afterwards: Tools\assets.ps1 mesh
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
Add-Type @"
using System; using System.Collections.Generic; using System.IO; using System.Text;
public class Model
{
	struct V { public double X, Y, Z, Nx, Ny, Nz; public byte R, G, B, A; }
	List<V> Vs = new List<V>(); List<uint> Is = new List<uint>();
	public static double[] P(double x, double y, double z) { return new double[] { x, y, z }; }
	static double[] Sub(double[] a, double[] b) { return P(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }
	static double[] Cross(double[] a, double[] b) { return P(a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]); }
	static double Dot(double[] a, double[] b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
	static double[] Norm(double[] a) { double l = Math.Sqrt(Dot(a, a)); return l < 1e-9 ? P(0, 0, 1) : P(a[0] / l, a[1] / l, a[2] / l); }
	static byte Q(double k) { return (byte)Math.Max(0, Math.Min(255, k * 255.0 + 0.5)); }
	uint Add(double[] p, double[] n, double[] c) { V v = new V(); v.X = p[0]; v.Y = p[1]; v.Z = p[2]; v.Nx = n[0]; v.Ny = n[1]; v.Nz = n[2]; v.R = Q(c[0]); v.G = Q(c[1]); v.B = Q(c[2]); v.A = Q(c[3]); Vs.Add(v); return (uint)Vs.Count - 1; }
	/** Faces away from a point inside. c: colour of each corner */
	public void Tri(double[] a, double[] b, double[] d, double[] inside, double[] ca, double[] cb, double[] cd, double[][] smooth)
	{
		double[] n = Norm(Cross(Sub(b, a), Sub(d, a))), m = P((a[0] + b[0] + d[0]) / 3, (a[1] + b[1] + d[1]) / 3, (a[2] + b[2] + d[2]) / 3);
		if (Dot(n, Sub(m, inside)) < 0) n = P(-n[0], -n[1], -n[2]);
		uint i = Add(a, smooth == null ? n : smooth[0], ca), j = Add(b, smooth == null ? n : smooth[1], cb), k = Add(d, smooth == null ? n : smooth[2], cd);
		// the engine wants them this way round
		if (Dot(Cross(Sub(b, d), Sub(a, d)), n) >= 0) { Is.Add(i); Is.Add(j); Is.Add(k); } else { Is.Add(i); Is.Add(k); Is.Add(j); }
	}
	public void Quad(double[] a, double[] b, double[] d, double[] e, double[] inside, double[] c) { Tri(a, b, d, inside, c, c, c, null); Tri(a, d, e, inside, c, c, c, null); }
	/** A body turned on a lathe: heights and radii, squashed to the sides. colour(share of the height, angle) */
	public void Lathe(double[] at, double[] z, double[] r, int around, double wide, double deep, Func<double, double, double[]> colour)
	{
		int m = z.Length;
		Func<int, int, double[]> pos = (i, k) => { double a = Math.PI * 2 * k / around; return P(at[0] + Math.Cos(a) * r[i] * deep, at[1] + Math.Sin(a) * r[i] * wide, at[2] + z[i]); };
		Func<int, int, double[]> nor = (i, k) => { int lo = Math.Max(0, i - 1), hi = Math.Min(m - 1, i + 1); double dz = z[hi] - z[lo], dr = r[hi] - r[lo], a = Math.PI * 2 * k / around; return Norm(P(Math.Cos(a) * dz / deep, Math.Sin(a) * dz / wide, -dr)); };
		double[] mid = P(at[0], at[1], at[2] + (z[0] + z[m - 1]) / 2);
		for (int i = 0; i + 1 < m; ++i) for (int k = 0; k < around; ++k)
		{
			double[] a = pos(i, k), b = pos(i, k + 1), d = pos(i + 1, k + 1), e = pos(i + 1, k);
			double an = Math.PI * 2 * (k + 0.5) / around, h = (z[i] + z[i + 1]) / 2;
			double[] c = colour(h, an);
			if (r[i] > 1e-6) Tri(a, b, d, mid, c, c, c, new double[][] { nor(i, k), nor(i, k + 1), nor(i + 1, k + 1) });
			if (r[i + 1] > 1e-6) Tri(a, d, e, mid, c, c, c, new double[][] { nor(i, k), nor(i + 1, k + 1), nor(i + 1, k) });
		}
	}
	public void Box(double[] at, double[] x, double[] y, double[] z, double[] c)
	{
		Func<int, int, int, double[]> q = (i, j, k) => P(at[0] + x[0] * i + y[0] * j + z[0] * k, at[1] + x[1] * i + y[1] * j + z[1] * k, at[2] + x[2] * i + y[2] * j + z[2] * k);
		Quad(q(1, -1, -1), q(1, 1, -1), q(1, 1, 1), q(1, -1, 1), at, c); Quad(q(-1, -1, -1), q(-1, 1, -1), q(-1, 1, 1), q(-1, -1, 1), at, c);
		Quad(q(-1, 1, -1), q(1, 1, -1), q(1, 1, 1), q(-1, 1, 1), at, c); Quad(q(-1, -1, -1), q(1, -1, -1), q(1, -1, 1), q(-1, -1, 1), at, c);
		Quad(q(-1, -1, 1), q(1, -1, 1), q(1, 1, 1), q(-1, 1, 1), at, c); Quad(q(-1, -1, -1), q(1, -1, -1), q(1, 1, -1), q(-1, 1, -1), at, c);
	}
	public int Save(string file, string section)
	{
		MemoryStream mem = new MemoryStream();
		using (BinaryWriter w = new BinaryWriter(mem))
		{
			w.Write(Encoding.ASCII.GetBytes("TIPM")); w.Write((uint)1); w.Write((uint)Vs.Count); w.Write((uint)(Is.Count / 3)); w.Write((uint)0); w.Write((uint)1);
			byte[] name = new byte[32]; Encoding.ASCII.GetBytes(section).CopyTo(name, 0); w.Write(name); w.Write((uint)0); w.Write((uint)(Is.Count / 3));
			foreach (V v in Vs)
			{
				foreach (double d in new double[] { v.X, v.Y, v.Z, v.Nx, v.Ny, v.Nz }) w.Write((float)d);
				w.Write(v.R); w.Write(v.G); w.Write(v.B); w.Write(v.A);
				for (int i = 0; i < 6; ++i) w.Write(0f);
				w.Write((uint)0); w.Write((uint)0);
			}
			foreach (uint i in Is) w.Write(i);
		}
		byte[] all = mem.ToArray();
		bool same = File.Exists(file);
		if (same) { byte[] was = File.ReadAllBytes(file); same = was.Length == all.Length; for (int i = 0; same && i < all.Length; ++i) if (was[i] != all[i]) same = false; }
		if (!same) File.WriteAllBytes(file, all);
		return Is.Count / 3;
	}

	/** One metre high, broken off somewhere. Colour of all that follows: r which part, g light, b height */
	public static Model Stone(int seed, double wide, double sharp)
	{
		Model M = new Model(); Random R = new Random(seed);
		const int A = 9, B = 6; double[][][] p = new double[B + 1][][];
		for (int i = 0; i <= B; ++i)
		{
			p[i] = new double[A][]; double t = Math.PI * i / B;
			for (int k = 0; k < A; ++k)
			{
				double an = Math.PI * 2 * (k + 0.5 * (i % 2)) / A, r = 1 + sharp * (R.NextDouble() - 0.5);
				if (i == 0 || i == B) { r = 1; an = 0; }
				p[i][k] = P(Math.Cos(an) * Math.Sin(t) * wide * r * 50 * 1.18, Math.Sin(an) * Math.Sin(t) * wide * r * 50, 42 - Math.Cos(t) * 58 * (0.86 + 0.14 * r));
			}
		}
		double[] c = P(0, 0, 40); Func<double[], double[]> C = q => new double[] { 0, Math.Max(0.35, Math.Min(1, 0.45 + q[2] / 60.0)), Math.Max(0, Math.Min(1, q[2] / 100.0)), 1 };
		for (int i = 0; i < B; ++i) for (int k = 0; k < A; ++k)
		{
			int n = (k + 1) % A; double[] a = p[i][k], b = p[i][n], d = p[i + 1][n], e = p[i + 1][k];
			if (i > 0) M.Tri(a, b, d, c, C(a), C(b), C(d), null);
			if (i < B - 1) M.Tri(a, d, e, c, C(a), C(d), C(e), null);
		}
		return M;
	}
	void Prism(double[] at, double[] to, double r0, double r1, double tip, int sides, double turn, double part)
	{
		double[] d = Norm(Sub(to, at)), x = Norm(Cross(Math.Abs(d[2]) < 0.9 ? P(0, 0, 1) : P(1, 0, 0), d)), y = Cross(d, x); double len = Math.Sqrt(Dot(Sub(to, at), Sub(to, at)));
		Func<double, double, int, double[]> q = (h, r, k) => { double a = turn + Math.PI * 2 * k / sides; return P(at[0] + d[0] * h + (x[0] * Math.Cos(a) + y[0] * Math.Sin(a)) * r, at[1] + d[1] * h + (x[1] * Math.Cos(a) + y[1] * Math.Sin(a)) * r, at[2] + d[2] * h + (x[2] * Math.Cos(a) + y[2] * Math.Sin(a)) * r); };
		Func<double, double[]> C = h => new double[] { part, 0.45 + 0.55 * h / len, Math.Max(0, Math.Min(1, h / len)), 1 };
		double[] mid = q(len * 0.5, 0, 0), top = q(len, 0, 0);
		for (int k = 0; k < sides; ++k)
		{
			double[] a = q(0, r0, k), b = q(0, r0, k + 1), e = q(len * (1 - tip), r1, k), f = q(len * (1 - tip), r1, k + 1);
			M_Quad(a, b, f, e, mid, C(0), C(len * (1 - tip)));
			Tri(e, f, top, mid, C(len * (1 - tip)), C(len * (1 - tip)), C(len), null);
		}
	}
	void M_Quad(double[] a, double[] b, double[] d, double[] e, double[] inside, double[] low, double[] high) { Tri(a, b, d, inside, low, low, high, null); Tri(a, d, e, inside, low, high, high, null); }
	/** What grows up to meet what hangs down */
	public static Model Drip(int seed, int many)
	{
		Model M = new Model(); Random R = new Random(seed);
		for (int i = 0; i < many; ++i)
		{
			double h = i == 0 ? 100 : 25 + 45 * R.NextDouble(), r = h * (0.13 + 0.05 * R.NextDouble()), a = R.NextDouble() * 6.28, off = i == 0 ? 0 : 14 + 16 * R.NextDouble();
			double x = Math.Cos(a) * off, y = Math.Sin(a) * off, w = 0; int K = 7; double turn = R.NextDouble();
			double[] z = { -6, h * 0.10, h * 0.34, h * 0.62, h * 0.86, h }, rr = { r * 1.55, r, r * 0.74, r * 0.46, r * 0.22, 0 };
			double[][][] p = new double[6][][];
			for (int s = 0; s < 6; ++s) { p[s] = new double[K][]; w += (R.NextDouble() - 0.5) * r * 0.22; for (int k = 0; k < K; ++k) { double an = turn + Math.PI * 2 * k / K, q = rr[s] * (0.88 + 0.24 * R.NextDouble()); p[s][k] = P(x + w + Math.Cos(an) * q, y + Math.Sin(an) * q, z[s]); } }
			for (int s = 0; s < 5; ++s) for (int k = 0; k < K; ++k)
			{
				int n = (k + 1) % K; double[] c = P(x + w, y, (z[s] + z[s + 1]) / 2), c0 = { 0, 0.45 + 0.55 * s / 5.0, z[s] < 0 ? 0 : z[s] / 100, 1 }, c1 = { 0, 0.45 + 0.55 * (s + 1) / 5.0, z[s + 1] / 100, 1 };
				M.Tri(p[s][k], p[s][n], p[s + 1][n], c, c0, c0, c1, null); if (s < 4) M.Tri(p[s][k], p[s + 1][n], p[s + 1][k], c, c0, c1, c1, null);
			}
		}
		return M;
	}
	/** Six-sided things that all come out of the same place: crystals, and basalt */
	public static Model Prisms(int seed, int many, double lean, double tip)
	{
		Model M = new Model(); Random R = new Random(seed);
		for (int i = 0; i < many; ++i)
		{
			double h = i == 0 ? 108 : 100 * (0.34 + 0.50 * R.NextDouble()), a = 6.28 * (i + 0.6 * R.NextDouble()) / Math.Max(1, many - 1), off = i == 0 ? 0 : 9 + 13 * R.NextDouble(), r = 6.5 + 5.5 * R.NextDouble(), l = i == 0 ? lean * 0.15 : lean * (0.55 + 0.6 * R.NextDouble());
			M.Prism(P(Math.Cos(a) * off, Math.Sin(a) * off, -8), P(Math.Cos(a) * (off + h * l), Math.Sin(a) * (off + h * l), h * Math.Sqrt(Math.Max(0.1, 1 - l * l))), r, r * 0.88, tip * (0.8 + 0.4 * R.NextDouble()), 6, R.NextDouble() * 3, 1);
		}
		return M;
	}
	/** Long leaves that the current plays with */
	public static Model Kelp(int seed, int many, double wide)
	{
		Model M = new Model(); Random R = new Random(seed);
		for (int i = 0; i < many; ++i)
		{
			double a = R.NextDouble() * 6.28, h = i == 0 ? 100 : 55 + 42 * R.NextDouble(), lean = 0.05 + 0.10 * R.NextDouble(), w = wide * (0.7 + 0.6 * R.NextDouble()), off = 3 + 5 * R.NextDouble(), ph = R.NextDouble() * 6; const int S = 9;
			double[] dir = P(Math.Cos(a), Math.Sin(a), 0), side = P(-Math.Sin(a), Math.Cos(a), 0); double[][] L = new double[S + 1][], Q2 = new double[S + 1][];
			for (int s = 0; s <= S; ++s)
			{
				double t = (double)s / S, o = off + h * lean * t * t + 3.2 * Math.Sin(t * 7 + ph), k = w * Math.Pow(Math.Sin(Math.PI * (0.10 + 0.90 * t)), 0.7) * (s % 2 == 0 ? 1.0 : 0.72), z = h * t - 4;
				L[s] = P(dir[0] * o - side[0] * k, dir[1] * o - side[1] * k, z); Q2[s] = P(dir[0] * o + side[0] * k, dir[1] * o + side[1] * k, z + 1.2 * Math.Sin(s * 2.1));
			}
			for (int s = 0; s < S; ++s)
			{
				double t0 = (double)s / S, t1 = (s + 1.0) / S; double[] c0 = { 0, 0.4 + 0.6 * t0, t0 * h / 100, 1 }, c1 = { 0, 0.4 + 0.6 * t1, t1 * h / 100, 1 }, back = P(L[s][0] - dir[0] * 50, L[s][1] - dir[1] * 50, L[s][2]);
				M.Tri(L[s], Q2[s], Q2[s + 1], back, c0, c0, c1, null); M.Tri(L[s], Q2[s + 1], L[s + 1], back, c0, c1, c1, null);
			}
		}
		return M;
	}
	/** Branches on branches on branches */
	public static Model Coral(int seed, bool flat)
	{
		Model M = new Model(); Random R = new Random(seed);
		Action<double[], double[], double, double, int> grow = null;
		grow = (at, d, len, r, deep) =>
		{
			double[] to = P(at[0] + d[0] * len, at[1] + d[1] * len, at[2] + d[2] * len), x = Norm(Cross(Math.Abs(d[2]) < 0.9 ? P(0, 0, 1) : P(1, 0, 0), d)), y = Cross(d, x), mid = P((at[0] + to[0]) / 2, (at[1] + to[1]) / 2, (at[2] + to[2]) / 2); int K = deep > 1 ? 5 : 4; double r1 = r * (deep == 0 ? 0.55 : 0.74);
			Func<double[], double[]> C = q => new double[] { 1, 0.5 + 0.5 * Math.Min(1, q[2] / 90.0), Math.Max(0, Math.Min(1, q[2] / 100.0)), 1 };
			for (int k = 0; k < K; ++k)
			{
				double a = Math.PI * 2 * k / K, b = Math.PI * 2 * (k + 1) / K;
				double[] p0 = P(at[0] + (x[0] * Math.Cos(a) + y[0] * Math.Sin(a)) * r, at[1] + (x[1] * Math.Cos(a) + y[1] * Math.Sin(a)) * r, at[2] + (x[2] * Math.Cos(a) + y[2] * Math.Sin(a)) * r), p1 = P(at[0] + (x[0] * Math.Cos(b) + y[0] * Math.Sin(b)) * r, at[1] + (x[1] * Math.Cos(b) + y[1] * Math.Sin(b)) * r, at[2] + (x[2] * Math.Cos(b) + y[2] * Math.Sin(b)) * r);
				double[] p2 = P(to[0] + (x[0] * Math.Cos(b) + y[0] * Math.Sin(b)) * r1, to[1] + (x[1] * Math.Cos(b) + y[1] * Math.Sin(b)) * r1, to[2] + (x[2] * Math.Cos(b) + y[2] * Math.Sin(b)) * r1), p3 = P(to[0] + (x[0] * Math.Cos(a) + y[0] * Math.Sin(a)) * r1, to[1] + (x[1] * Math.Cos(a) + y[1] * Math.Sin(a)) * r1, to[2] + (x[2] * Math.Cos(a) + y[2] * Math.Sin(a)) * r1);
				M.Tri(p0, p1, p2, mid, C(p0), C(p1), C(p2), null); M.Tri(p0, p2, p3, mid, C(p0), C(p2), C(p3), null);
				if (deep == 0) { double[] tip = P(to[0] + d[0] * r * 1.4, to[1] + d[1] * r * 1.4, to[2] + d[2] * r * 1.4); M.Tri(p3, p2, tip, mid, C(p3), C(p2), C(tip), null); }
			}
			if (deep == 0) return;
			int many = deep > 2 ? 4 : 2 + (R.NextDouble() < 0.45 ? 1 : 0);
			for (int i = 0; i < many; ++i)
			{
				double a = 6.28 * (i + 0.7 * R.NextDouble()) / many, s = 0.50 + 0.34 * R.NextDouble(); double sx = Math.Cos(a) * s, sy = flat ? Math.Sin(a) * s * 0.16 : Math.Sin(a) * s;
				grow(to, Norm(P(d[0] + x[0] * sx + y[0] * sy, d[1] + x[1] * sx + y[1] * sy, d[2] + x[2] * sx + y[2] * sy + 0.30)), len * (0.70 + 0.22 * R.NextDouble()), r1, deep - 1);
			}
		};
		grow(P(0, 0, -6), Norm(P(0.05, 0.02, 1)), 30, 5.4, 3);
		return M;
	}

	/** A goldfish bowl for the head, 10 cm wide: the glass, or the ring it stands on. Its middle is the middle of the ball */
	public static Model Bowl(bool glass)
	{
		Model M = new Model();
		if (glass)
		{
			int N = 18; double[] z = new double[N + 1], r = new double[N + 1];
			for (int i = 0; i <= N; ++i) { double a = -0.62 + (Math.PI / 2 + 0.62) * i / N; z[i] = 10 * Math.Sin(a); r[i] = i == N ? 0 : 10 * Math.Cos(a); }
			M.Lathe(P(0, 0, 0), z, r, 28, 1, 1, (h, a) => new double[] { 0.93, 0.97, 1.0, 0.25 });
			return M;
		}
		int K = 10; double[] zr = new double[K + 1], rr = new double[K + 1];
		for (int i = 0; i <= K; ++i) { double a = -Math.PI / 2 + Math.PI * i / K; zr[i] = -5.9 + 0.85 * Math.Sin(a); rr[i] = 7.9 + 0.95 * Math.Cos(a); }
		M.Lathe(P(0, 0, 0), zr, rr, 24, 1, 1, (h, a) => ((int)Math.Floor(a / (Math.PI * 2) * 12)) % 2 == 0 ? new double[] { 0.93, 0.94, 0.96, 1 } : new double[] { 1.0, 0.45, 0.06, 1 });
		return M;
	}
	/** One metre high. Colour: r needles, g light, b height */
	public static Model Pine(int seed, int layers, double radius, double foot, double ragged, int points)
	{
		Model M = new Model(); Random R = new Random(seed);
		Func<double, double, double, double[]> C = (n, l, h) => new double[] { n, l, h, 1 };
		double bow = (R.NextDouble() - 0.5) * 5;
		Func<double, double[]> stem = h => P(bow * h * h, bow * 0.6 * Math.Sin(h * 3), h * 100);
		// ---- the trunk
		int K = 6; double tr = 1.9 + radius * 3.0;
		for (int k = 0; k < K; ++k)
		{
			double a = Math.PI * 2 * k / K, b = Math.PI * 2 * (k + 1) / K, top = foot + 0.16;
			double[] s = stem(top);
			double[] p0 = P(Math.Cos(a) * tr, Math.Sin(a) * tr, -6), p1 = P(Math.Cos(b) * tr, Math.Sin(b) * tr, -6), p2 = P(s[0] + Math.Cos(b) * tr * 0.7, s[1] + Math.Sin(b) * tr * 0.7, s[2]), p3 = P(s[0] + Math.Cos(a) * tr * 0.7, s[1] + Math.Sin(a) * tr * 0.7, s[2]);
			M.Tri(p0, p1, p2, P(0, 0, 5), C(0, 0.8, 0), C(0, 0.8, 0), C(0, 0.35, 0.1), null); M.Tri(p0, p2, p3, P(0, 0, 5), C(0, 0.8, 0), C(0, 0.35, 0.1), C(0, 0.35, 0.1), null);
		}
		// ---- skirts of branches, one over the other
		double span = (1.0 - foot) / layers;
		for (int i = 0; i < layers; ++i)
		{
			double t = (double)i / layers, low = foot + span * i, tall = span * (i == layers - 1 ? 1.0 : 1.95), rad = 100 * radius * Math.Pow(1 - t, 0.82) * (1 + ragged * (R.NextDouble() - 0.5)) + 2.0, turn = R.NextDouble() * 6.28;
			double[] tip = stem(Math.Min(1.0, low + tall)), mid = stem(low + tall * 0.12);
			double[][] rim = new double[points * 2][];
			for (int k = 0; k < points * 2; ++k)
			{
				double a = turn + Math.PI * k / points, q = k % 2 == 0 ? rad * (1 + ragged * 0.7 * (R.NextDouble() - 0.5)) : rad * 0.60;
				rim[k] = P(mid[0] + Math.Cos(a) * q, mid[1] + Math.Sin(a) * q, low * 100 - (k % 2 == 0 ? rad * 0.16 : -rad * 0.10));
			}
			for (int k = 0; k < points * 2; ++k)
			{
				double[] a = rim[k], b = rim[(k + 1) % (points * 2)];
				M.Tri(a, b, tip, P(mid[0], mid[1], low * 100 - rad), C(1, k % 2 == 0 ? 1.0 : 0.62, low), C(1, k % 2 == 0 ? 0.62 : 1.0, low), C(1, 0.55 + 0.45 * t, Math.Min(1, low + tall)), null);
				M.Tri(a, b, mid, P(mid[0], mid[1], low * 100 + rad), C(1, 0.45, low), C(1, 0.45, low), C(1, 0.20, low), null);
			}
		}
		return M;
	}

	/** Looks along X, a metre high, arms up */
	public static Model Fan()
	{
		Model M = new Model();
		double[] coat = { 0, 0, 0, 0.5 }, scarf = { 0, 0, 0, 0 }, white = { 0.90, 0.90, 0.88, 1 }, orange = { 0.98, 0.55, 0.10, 1 }, black = { 0.05, 0.05, 0.06, 1 };
		Func<double, bool> front = a => Math.Cos(a) > 0.45;
		M.Lathe(P(0, 0, 3), new double[] { 0, 8, 26, 46, 62, 70 }, new double[] { 11, 22, 27, 23, 16, 10 }, 10, 1.0, 0.94, (h, a) => front(a) && h > 4 && h < 60 ? white : coat);
		M.Lathe(P(1, 0, 66), new double[] { 0, 5, 10 }, new double[] { 16.5, 18.5, 15.0 }, 10, 1.0, 1.0, (h, a) => scarf);
		M.Lathe(P(1, 0, 74), new double[] { 0, 9, 19, 26 }, new double[] { 12, 16, 13, 0 }, 10, 1.0, 1.0, (h, a) => Math.Cos(a) > 0.6 && h > 3 && h < 18 ? white : coat);
		// beak, eyes, feet
		double[] b0 = P(15, -4.5, 83), b1 = P(15, 4.5, 83), b2 = P(15, 0, 87.5), b3 = P(27, 0, 83.5), b4 = P(15, 0, 79.5), inB = P(16, 0, 83.4);
		M.Tri(b0, b2, b3, inB, orange, orange, orange, null); M.Tri(b1, b2, b3, inB, orange, orange, orange, null); M.Tri(b0, b4, b3, inB, orange, orange, orange, null); M.Tri(b1, b4, b3, inB, orange, orange, orange, null);
		foreach (int s in new int[] { -1, 1 })
		{
			M.Box(P(15.2, 5.4 * s, 90), P(1.4, 0.7 * s, 0), P(-0.5 * s, 1.9, 0), P(0, 0, 2.4), black);
			M.Box(P(7, 9 * s, 2), P(11, 1.5 * s, 0), P(-1.0 * s, 6, 0), P(0, 0, 2), orange);
			// flippers in the air
			double[] sh = P(0, 19 * s, 58), el = P(4, 38 * s, 78), en = P(6, 40 * s, 98);
			double[] x = P(6.5, 0, 0);
			M.Quad(P(sh[0] - 5, sh[1], sh[2] - 6), P(sh[0] + 6, sh[1], sh[2] - 6), P(el[0] + 6, el[1], el[2]), P(el[0] - 5, el[1], el[2]), P(0, 20 * s, 90), coat);
			M.Quad(P(sh[0] - 5, sh[1], sh[2] + 5), P(sh[0] + 6, sh[1], sh[2] + 5), P(el[0] + 6, el[1] - 3 * s, el[2] + 3), P(el[0] - 5, el[1] - 3 * s, el[2] + 3), P(0, 40 * s, 40), coat);
			M.Tri(P(el[0] - 5, el[1], el[2]), P(el[0] + 6, el[1], el[2]), en, P(0, 20 * s, 90), coat, coat, coat, null);
			M.Tri(P(el[0] - 5, el[1] - 3 * s, el[2] + 3), P(el[0] + 6, el[1] - 3 * s, el[2] + 3), en, P(0, 60 * s, 80), coat, coat, coat, null);
			M.Quad(P(sh[0] + 6, sh[1], sh[2] - 6), P(sh[0] + 6, sh[1], sh[2] + 5), P(el[0] + 6, el[1] - 3 * s, el[2] + 3), P(el[0] + 6, el[1], el[2]), P(-20, 30 * s, 65), white);
			M.Quad(P(sh[0] - 5, sh[1], sh[2] - 6), P(sh[0] - 5, sh[1], sh[2] + 5), P(el[0] - 5, el[1] - 3 * s, el[2] + 3), P(el[0] - 5, el[1], el[2]), P(20, 30 * s, 65), coat);
		}
		return M;
	}
}
"@
New-Item -ItemType Directory -Force "$root\Art\meshes" | Out-Null
$n = @()
$n += [Model]::Pine(3, 8, 0.165, 0.10, 0.22, 6).Save("$root\Art\meshes\pine_0.tipm", 'pine')
$n += [Model]::Pine(8, 7, 0.235, 0.12, 0.28, 7).Save("$root\Art\meshes\pine_1.tipm", 'pine')
$n += [Model]::Pine(21, 5, 0.270, 0.06, 0.20, 7).Save("$root\Art\meshes\pine_2.tipm", 'pine')
$n += [Model]::Pine(34, 6, 0.185, 0.20, 0.65, 5).Save("$root\Art\meshes\pine_3.tipm", 'pine')
$n += [Model]::Fan().Save("$root\Art\meshes\crowd.tipm", 'crowd')
$n += [Model]::Stone(3, 1.25, 0.42).Save("$root\Art\meshes\stone_0.tipm", 'wild')
$n += [Model]::Stone(12, 0.95, 0.60).Save("$root\Art\meshes\stone_1.tipm", 'wild')
$n += [Model]::Stone(27, 1.70, 0.36).Save("$root\Art\meshes\stone_2.tipm", 'wild')
$n += [Model]::Stone(41, 0.80, 0.74).Save("$root\Art\meshes\stone_3.tipm", 'wild')
$n += [Model]::Drip(5, 3).Save("$root\Art\meshes\spike_0.tipm", 'wild')
$n += [Model]::Drip(18, 5).Save("$root\Art\meshes\spike_1.tipm", 'wild')
$n += [Model]::Prisms(9, 7, 0.46, 0.24).Save("$root\Art\meshes\spike_2.tipm", 'wild')
$n += [Model]::Prisms(23, 5, 0.30, 0.20).Save("$root\Art\meshes\spike_3.tipm", 'wild')
$n += [Model]::Prisms(31, 13, 0.05, 0.02).Save("$root\Art\meshes\basalt_0.tipm", 'wild')
$n += [Model]::Prisms(47, 9, 0.09, 0.03).Save("$root\Art\meshes\basalt_1.tipm", 'wild')
$n += [Model]::Kelp(4, 7, 3.4).Save("$root\Art\meshes\kelp_0.tipm", 'wild')
$n += [Model]::Kelp(15, 11, 2.4).Save("$root\Art\meshes\kelp_1.tipm", 'wild')
$n += [Model]::Coral(8, $false).Save("$root\Art\meshes\kelp_2.tipm", 'wild')
$n += [Model]::Coral(19, $true).Save("$root\Art\meshes\kelp_3.tipm", 'wild')
$n += [Model]::Bowl($false).Save("$root\Art\meshes\bowl.tipm", 'main')
$n += [Model]::Bowl($true).Save("$root\Art\meshes\bowl_glass.tipm", 'glass')
"triangles: $($n -join ', ')"
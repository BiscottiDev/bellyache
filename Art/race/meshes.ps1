# Makes the simple models that stand around a circuit by the hundred: four snowy pines, and a penguin that has bought a ticket.
# Written: Art\meshes\*.tipm. Afterwards: import with -run=TipImport -only=mesh -name=pine (or crowd)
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
		using (BinaryWriter w = new BinaryWriter(File.Create(file)))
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
		return Is.Count / 3;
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
"triangles: $($n -join ', ')"
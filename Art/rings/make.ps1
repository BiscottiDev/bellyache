# Turns the real shapes of famous circuits (raw\*.txt) into rings a penguin can slide on (Content\Data\rings\*.txt).
#
# raw\<name>.txt    x (east) y (north) name-of-the-section, metres, one point per line, a closed lap
# raw\<name>.h.txt  metres along the lap, height above the sea
# The shapes come from OpenStreetMap (c) OpenStreetMap contributors, ODbL 1.0; the heights from SRTM (public domain).
#
# What happens to them: they are made smaller, tight corners are opened until they can be driven, and pieces that come too close to
# each other are pushed apart. Written: X (east) Y (south, as in Unreal) Z, a point every 4 m, and the names of the sections.
#
#   Art\rings\make.ps1 [-Only spa] [-Maps folder]
param([string]$Only, [string]$Maps)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$out = Join-Path $root 'Content\Data\rings'
New-Item -ItemType Directory -Force $out | Out-Null
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Text;
public static class Ring
{
    static CultureInfo CI = CultureInfo.InvariantCulture;
    static double D(string s) { return double.Parse(s, CI); }
    struct V { public double X, Y; public V(double x, double y) { X = x; Y = y; } public double Len { get { return Math.Sqrt(X * X + Y * Y); } }
        public static V operator +(V a, V b) { return new V(a.X + b.X, a.Y + b.Y); } public static V operator -(V a, V b) { return new V(a.X - b.X, a.Y - b.Y); } public static V operator *(V a, double k) { return new V(a.X * k, a.Y * k); } }
    static V[] Even(V[] p, int n, out double total)
    {
        int m = p.Length; var s = new double[m + 1];
        for (int i = 0; i < m; i++) s[i + 1] = s[i] + (p[(i + 1) % m] - p[i]).Len;
        total = s[m]; var r = new V[n]; int j = 0;
        for (int i = 0; i < n; i++) { double a = total * i / n; while (s[j + 1] < a) j++; double f = (a - s[j]) / Math.Max(1e-9, s[j + 1] - s[j]); r[i] = p[j] + (p[(j + 1) % m] - p[j]) * f; }
        return r;
    }
    static bool Cross(V a, V b, V c, V d) { Func<V, V, V, double> o = (p, q, r) => (q.X - p.X) * (r.Y - p.Y) - (q.Y - p.Y) * (r.X - p.X); return o(a, b, c) * o(a, b, d) < 0 && o(c, d, a) * o(c, d, b) < 0; }
    public static string Make(string raw, string heights, string file, string map, double scale, double start, bool flip, double rmin, double apart, double soft)
    {
        // ---- read
        var P = new List<V>(); var N = new List<string>();
        foreach (var l in File.ReadAllLines(raw, Encoding.UTF8)) { var w = l.Split(new[] { ' ' }, 3); if (w.Length < 2) continue; P.Add(new V(D(w[0]), -D(w[1]))); N.Add(w.Length > 2 ? w[2].Trim() : ""); }
        int m = P.Count; var at = new double[m + 1]; for (int i = 0; i < m; i++) at[i + 1] = at[i] + (P[(i + 1) % m] - P[i]).Len;
        double lap = at[m];
        var hs = new List<double[]>();
        if (heights != "") foreach (var l in File.ReadAllLines(heights)) { var w = l.Split(' '); if (w.Length > 1) hs.Add(new[] { D(w[0]), D(w[1]) }); }
        // ---- even steps of the real lap, from the start line, 2 m each
        int n0 = (int)(lap / 2.0); var fine = new V[n0]; var name = new string[n0]; var high = new double[n0]; int k = 0;
        for (int i = 0; i < n0; i++)
        {
            double a = (start + (flip ? -1 : 1) * lap * i / n0) % lap; if (a < 0) a += lap;
            k = Array.BinarySearch(at, a); if (k < 0) k = ~k - 1; if (k >= m) k = m - 1;
            double f = (a - at[k]) / Math.Max(1e-9, at[k + 1] - at[k]); fine[i] = P[k] + (P[(k + 1) % m] - P[k]) * f; name[i] = N[k];
            if (hs.Count > 0) { double u = a / lap * hs.Count; int q = (int)u; high[i] = hs[q % hs.Count][1] + (hs[(q + 1) % hs.Count][1] - hs[q % hs.Count][1]) * (u - q); }
        }
        // the heights come from space, trees and bridges included: smooth
        if (hs.Count > 0) { int w = (int)(soft / 2.0); for (int pass = 0; pass < 3; pass++) { var h2 = new double[n0]; double sum = 0; for (int i = -w; i <= w; i++) sum += high[(i + n0) % n0]; for (int i = 0; i < n0; i++) { h2[i] = sum / (2 * w + 1); sum += high[(i + w + 1) % n0] - high[(i - w + n0) % n0]; } high = h2; } }
        // ---- smaller, a point every 4 m
        for (int i = 0; i < n0; i++) fine[i] = fine[i] * scale;
        double L; int n = (int)Math.Round(lap * scale / 4.0); var x = Even(fine, n, out L); var home = (V[])x.Clone();
        var idx = new int[n]; for (int i = 0; i < n; i++) idx[i] = (int)((double)i / n * n0);
        double h = L / n;
        // where the lap crosses itself (a bridge), closeness is allowed
        var bridge = new List<int[]>(); for (int i = 0; i < n; i++) for (int j = i + 3; j < n; j++) if (!(i == 0 && j == n - 1) && Cross(x[i], x[(i + 1) % n], x[j], x[(j + 1) % n])) bridge.Add(new[] { i, j });
        Func<int, int, int> far = (i, j) => { int d = Math.Abs(i - j); return Math.Min(d, n - d); };
        // ---- relax
        double most = h * h / rmin; int near = (int)(apart * 1.75 / h) + 1; double cell = apart; int turns = 0; double worst = 0, tight = 0;
        for (int it = 0; it < 6000; it++)
        {
            turns = it; worst = 0; tight = 0;
            for (int pass = 0; pass < 2; pass++) for (int i = pass; i < n; i += 1)
            {
                int a = (i + n - 1) % n, b = (i + 1) % n; V d = x[a] + x[b] - x[i] * 2; double q = d.Len; if (q > tight) tight = q;
                if (q > most) { V e = d * (0.5 * (1 - most / q)); x[i] = x[i] + e * 0.5; x[a] = x[a] - e * 0.25; x[b] = x[b] - e * 0.25; }
            }
            if (it % 4 == 0)
            {
                var grid = new Dictionary<long, List<int>>();
                for (int i = 0; i < n; i++) { long key = (long)Math.Floor(x[i].X / cell) * 100003 + (long)Math.Floor(x[i].Y / cell); List<int> l; if (!grid.TryGetValue(key, out l)) grid[key] = l = new List<int>(); l.Add(i); }
                var push = new V[n];
                for (int i = 0; i < n; i++) for (int gx = -1; gx <= 1; gx++) for (int gy = -1; gy <= 1; gy++)
                {
                    long key = ((long)Math.Floor(x[i].X / cell) + gx) * 100003 + (long)Math.Floor(x[i].Y / cell) + gy; List<int> l; if (!grid.TryGetValue(key, out l)) continue;
                    foreach (int j in l)
                    {
                        if (j <= i || far(i, j) < near) continue; bool ok = false; foreach (var c in bridge) if ((far(i, c[0]) < 26 && far(j, c[1]) < 26) || (far(i, c[1]) < 26 && far(j, c[0]) < 26)) ok = true; if (ok) continue;
                        V d = x[i] - x[j]; double q = d.Len; if (q >= apart || q < 1e-6) continue; if (apart - q > worst) worst = apart - q;
                        V e = d * ((apart - q) / q * 0.16); for (int o = -5; o <= 5; o++) { double w = 1 - Math.Abs(o) / 6.0; push[(i + o + n) % n] += e * (w * 0.3); push[(j + o + n) % n] -= e * (w * 0.3); }
                    }
                }
                for (int i = 0; i < n; i++) { double q = push[i].Len; x[i] = x[i] + (q > 1 ? push[i] * (1 / q) : push[i]); }
            }
            for (int i = 0; i < n; i++) x[i] = x[i] + (home[i] - x[i]) * (it < 3000 ? 0.0008 : 0.0);
            if (it % 40 == 39) { double t2; x = Even(x, n, out t2); h = t2 / n; most = h * h / rmin; }
            if (it > 600 && worst < 0.15 && tight < most * 1.04) break;
        }
        // corners without kinks: smooth what is shorter than about 60 m, keep the size of everything else, and open again what became too tight
        for (int round = 0; round < 12; round++)
        {
            for (int it = 0; it < (round == 0 ? 60 : 12); it++) { double w = it % 2 == 0 ? 0.25 : -0.263; var o = new V[n]; for (int i = 0; i < n; i++) o[i] = x[i] + (x[(i + n - 1) % n] + x[(i + 1) % n] - x[i] * 2) * w; x = o; }
            tight = 0; for (int i = 0; i < n; i++) tight = Math.Max(tight, (x[(i + n - 1) % n] + x[(i + 1) % n] - x[i] * 2).Len);
            if (tight < most * 1.05) break;
            for (int it = 0; it < 200; it++) for (int i = 0; i < n; i++) { int a = (i + n - 1) % n, b = (i + 1) % n; V d = x[a] + x[b] - x[i] * 2; double q = d.Len; if (q > most * 0.96) { V e = d * (0.5 * (1 - most * 0.96 / q)); x[i] = x[i] + e * 0.5; x[a] = x[a] - e * 0.25; x[b] = x[b] - e * 0.25; } }
        }
        worst = 0; for (int i = 0; i < n; i++) for (int j = i + near; j < n; j++) { if (far(i, j) < near) continue; bool ok = false; foreach (var c in bridge) if ((far(i, c[0]) < 26 && far(j, c[1]) < 26) || (far(i, c[1]) < 26 && far(j, c[0]) < 26)) ok = true; if (!ok) worst = Math.Max(worst, apart - (x[i] - x[j]).Len); }
        double len; int nn; Even(x, n, out len); nn = (int)Math.Round(len / 4.0); var y = Even(x, nn, out len);
        // ---- write
        double cx = 0, cy = 0; foreach (var v in y) { cx += v.X / nn; cy += v.Y / nn; }
        double low = 1e9; for (int i = 0; i < n0; i++) low = Math.Min(low, high[i]);
        var sb = new StringBuilder(); sb.AppendLine("# x east, y south, z, metres; one lap, " + len.ToString("F0", CI) + " m. Shape (c) OpenStreetMap contributors (ODbL), made smaller and smoother by Art/rings/make.ps1");
        string last = null;
        for (int i = 0; i < nn; i++) { int o = (int)((double)i / nn * n0); string s = name[o]; sb.Append((y[i].X - cx).ToString("F2", CI)).Append(' ').Append((y[i].Y - cy).ToString("F2", CI)).Append(' ').Append(((high[o] - low) * scale).ToString("F2", CI)); if (s != last && s != "") sb.Append(' ').Append(s); last = s; sb.Append('\n'); }
        File.WriteAllText(file, sb.ToString(), new UTF8Encoding(false));
        // ---- a map
        if (map != "")
        {
            double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; foreach (var v in y) { x0 = Math.Min(x0, v.X); x1 = Math.Max(x1, v.X); y0 = Math.Min(y0, v.Y); y1 = Math.Max(y1, v.Y); }
            int W = 1500, H = 1050; double z = Math.Min((W - 120) / (x1 - x0), (H - 120) / (y1 - y0)); Func<V, PointF> px = v => new PointF((float)((v.X - (x0 + x1) / 2) * z + W / 2), (float)((v.Y - (y0 + y1) / 2) * z + H / 2));
            using (var b = new Bitmap(W, H)) using (var g = Graphics.FromImage(b)) using (var f = new Font("Arial", 9)) using (var f2 = new Font("Arial", 9, FontStyle.Bold))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias; g.Clear(Color.FromArgb(16, 24, 32));
                for (int i = 0; i < nn; i++)
                {
                    V a = y[(i + nn - 2) % nn], c = y[i], e = y[(i + 2) % nn]; V d1 = c - a, d2 = e - c; double turn = Math.Atan2(d1.X * d2.Y - d1.Y * d2.X, d1.X * d2.X + d1.Y * d2.Y) / 8.0; double r = 1 / Math.Max(1e-5, Math.Abs(turn));
                    Color col = r < 25 ? Color.Red : r < 45 ? Color.Orange : r < 90 ? Color.Gold : r < 180 ? Color.LightGreen : Color.DeepSkyBlue;
                    using (var pen = new Pen(col, (float)Math.Max(2.0, 13 * z))) g.DrawLine(pen, px(c), px(y[(i + 1) % nn]));
                }
                for (int i = 0; i < nn; i += 25) { var q = px(y[i]); V t = y[(i + 1) % nn] - y[i]; t = t * (1 / t.Len); g.FillEllipse(Brushes.White, q.X - 2, q.Y - 2, 4, 4); int o = (int)((double)i / nn * n0); g.DrawString((i * 4).ToString() + (hs.Count > 0 ? "/" + ((high[o] - low) * scale).ToString("F0", CI) : ""), f, Brushes.White, q.X + (float)(-t.Y * 18) - 12, q.Y + (float)(t.X * 18) - 7); }
                last = null; for (int i = 0; i < nn; i++) { int o = (int)((double)i / nn * n0); if (name[o] != last && name[o] != "") { var q = px(y[i]); V t = y[(i + 1) % nn] - y[i]; t = t * (1 / t.Len); g.DrawString(name[o], f2, Brushes.Yellow, q.X + (float)(t.Y * 26) - 20, q.Y - (float)(t.X * 26) - 7); } last = name[o]; }
                b.Save(map, System.Drawing.Imaging.ImageFormat.Png);
            }
        }
        return string.Format(CI, "{0,5:F0} m (from {1:F0}), {2} turns, tightest radius {3:F1} m, closest still {4:F2} m too near, bridges {5}, height {6:F0} m", len, lap, turns, h * h / Math.Max(1e-9, tight), worst, bridge.Count, (Max(high) - low) * scale);
    }
    static double Max(double[] a) { double m = -1e9; foreach (var v in a) m = Math.Max(m, v); return m; }
}
'@
# name = scale, start (metres of the real lap), other way round, smallest radius, distance between neighbours, smoothing of the heights
$all = [ordered]@{
	daytona = @(0.50, 3400, $false, 60, 40, 60); brands = @(0.58, 200, $false, 24, 27, 40); silverstone = @(0.50, 150, $false, 24, 28, 60); laguna = @(0.62, 1480, $false, 20, 27, 30); hockenheim = @(0.60, -250, $false, 18, 26, 60)
	lemans = @(0.46, -300, $false, 22, 27, 90); monaco = @(0.80, 330, $false, 14, 21, 40); suzuka = @(0.62, 350, $false, 20, 27, 60); spa = @(0.60, -260, $false, 20, 27, 50); nordschleife = @(0.50, 19230, $false, 19, 25, 60)
	# for people who have finished all of those
	interlagos = @(0.74, 0, $false, 17, 26, 60); bathurst = @(0.62, 150, $false, 17, 26, 60); roadatlanta = @(0.86, 3046, $false, 18, 27, 60); monza = @(0.72, 349, $false, 19, 30, 60)
}
foreach ($k in $all.Keys)
{
	if ($Only -and $k -ne $Only) { continue }
	$a = $all[$k]; $h = "$PSScriptRoot\raw\$k.h.txt"; if (-not (Test-Path $h)) { $h = '' }
	$map = ''; if ($Maps) { New-Item -ItemType Directory -Force $Maps | Out-Null; $map = Join-Path $Maps "$k.png" }
	"{0,-13} {1}" -f $k, [Ring]::Make("$PSScriptRoot\raw\$k.txt", $h, "$out\$k.txt", $map, $a[0], $a[1], $a[2], $a[3], $a[4], $a[5])
}

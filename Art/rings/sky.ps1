# The only circuit that has never existed anywhere: The Auroradrome. Straights and bends, one after the other; two straights are as long as
# they have to be for the lap to close. It crosses itself, high above and far below, so make.ps1 (which pushes neighbours apart) is not for it.
#
#   Art\rings\sky.ps1 [-Map file.png]
param([string]$Map = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @"
using System; using System.Collections.Generic; using System.Drawing; using System.Drawing.Drawing2D; using System.Globalization; using System.IO; using System.Text;
public static class Sky
{
    static CultureInfo CI = CultureInfo.InvariantCulture;
    class Seg { public string Name; public bool Bend; public double Long, Turn; public bool Free; }
    const double H = 0.5;
    static void Walk(List<Seg> S, out double[] X, out double[] Y, out double[] A, out int[] Id)
    {
        double all = 0; foreach (var s in S) all += s.Long;
        int n = (int)Math.Round(all / H); double h = all / n; var k = new double[n]; Id = new int[n];
        int j = 0; double end = S[0].Long, from = 0;
        for (int i = 0; i < n; i++) { double w = (i + 0.5) * h; while (w > end && j + 1 < S.Count) { from = end; j++; end += S[j].Long; } Id[i] = j; k[i] = S[j].Bend ? S[j].Turn / S[j].Long : 0; }
        // nobody turns a wheel at once: every bend begins and ends softly
        for (int pass = 0; pass < 3; pass++) { int r = (int)(9.0 / h); var o = new double[n]; double sum = 0; for (int i = -r; i <= r; i++) sum += k[(i + n) % n]; for (int i = 0; i < n; i++) { o[i] = sum / (2 * r + 1); sum += k[(i + r + 1) % n] - k[(i - r + n) % n]; } k = o; }
        X = new double[n + 1]; Y = new double[n + 1]; A = new double[n + 1];
        for (int i = 0; i < n; i++) { double a = A[i] + k[i] * h * 0.5; X[i + 1] = X[i] + Math.Cos(a) * h; Y[i + 1] = Y[i] + Math.Sin(a) * h; A[i + 1] = A[i] + k[i] * h; }
    }
    public static string Make(string plan, string file, string map, double start)
    {
        var S = new List<Seg>();
        foreach (var l in plan.Split('\n')) { var w = l.Trim().Split(new[] { ' ' }, 4, StringSplitOptions.RemoveEmptyEntries); if (w.Length < 3) continue;
            if (w[0] == "bend") { double r = double.Parse(w[1], CI), d = double.Parse(w[2], CI) * Math.PI / 180; S.Add(new Seg { Bend = true, Long = r * Math.Abs(d), Turn = d, Name = w.Length > 3 ? w[3] : "" }); }
            else S.Add(new Seg { Long = double.Parse(w[1], CI), Free = w[2] == "free", Name = w.Length > 3 ? w[3] : "" }); }
        double[] X, Y, A; int[] Id;
        var F = S.FindAll(s => s.Free);
        for (int it = 0; it < 12; it++)
        {
            Walk(S, out X, out Y, out A, out Id); int n1 = X.Length - 1; double ex = X[n1], ey = Y[n1];
            // how the end moves when one of the two free ones gets longer: along its own direction
            double[] ax = new double[2], ay = new double[2];
            for (int q = 0; q < 2; q++) { int m = 0, c = 0; double a = 0; for (int i = 0; i < n1; i++) if (S[Id[i]] == F[q]) { m++; if (m * H > F[q].Long * 0.5 && c == 0) { a = A[i]; c = 1; } } ax[q] = Math.Cos(a); ay[q] = Math.Sin(a); }
            double det = ax[0] * ay[1] - ax[1] * ay[0]; double u = (-ex * ay[1] + ey * ax[1]) / det, v = (-ey * ax[0] + ex * ay[0]) / det; F[0].Long += u; F[1].Long += v;
            if (Math.Abs(ex) + Math.Abs(ey) < 0.01) break;
        }
        Walk(S, out X, out Y, out A, out Id); int n = X.Length - 1; double gx = X[n], gy = Y[n]; for (int i = 0; i <= n; i++) { X[i] -= gx * i / n; Y[i] -= gy * i / n; } double all = 0; foreach (var s in S) all += s.Long;
        int m2 = (int)Math.Round(all / 4.0); double cx = 0, cy = 0; for (int i = 0; i < n; i++) { cx += X[i] / n; cy += Y[i] / n; }
        var sb = new StringBuilder(); sb.AppendLine("# x east, y south, z, metres; one lap, " + all.ToString("F0", CI) + " m. Invented, made by Art/rings/sky.ps1");
        for (int i = 0; i < m2; i++) { double w = (start + all * i / m2) / all * n; int a = (int)Math.Floor(w); double t = w - a; a %= n; sb.Append((X[a] + (X[a + 1] - X[a]) * t - cx).ToString("F2", CI)).Append(' ').Append((Y[a] + (Y[a + 1] - Y[a]) * t - cy).ToString("F2", CI)).Append(" 0.00\n"); }
        File.WriteAllText(file, sb.ToString(), new UTF8Encoding(false));
        var o = new StringBuilder(); double at = -start; foreach (var s in S) { o.AppendLine(string.Format(CI, "{0,6:F0} .. {1,6:F0}  {2} {3}", at, at + s.Long, s.Bend ? "bend " + (s.Turn * 180 / Math.PI).ToString("F0", CI) + " r" + (s.Long / Math.Abs(s.Turn)).ToString("F0", CI) : "straight", s.Name)); at += s.Long; }
        o.AppendLine(string.Format(CI, "lap {0:F0} m, open by {1:F3} {2:F3}", all, X[n], Y[n]));
        if (map != "")
        {
            double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (int i = 0; i < n; i++) { x0 = Math.Min(x0, X[i]); x1 = Math.Max(x1, X[i]); y0 = Math.Min(y0, Y[i]); y1 = Math.Max(y1, Y[i]); }
            int W = 1300, HH = 1050; double z = Math.Min((W - 120) / (x1 - x0), (HH - 120) / (y1 - y0)); Func<int, PointF> px = i => new PointF((float)((X[i] - (x0 + x1) / 2) * z + W / 2), (float)((Y[i] - (y0 + y1) / 2) * z + HH / 2));
            using (var b = new Bitmap(W, HH)) using (var g = Graphics.FromImage(b)) using (var f = new Font("Arial", 9)) { g.SmoothingMode = SmoothingMode.AntiAlias; g.Clear(Color.FromArgb(16, 24, 32)); using (var p1 = new Pen(Color.FromArgb(120, 230, 190), (float)(11 * z))) using (var p2 = new Pen(Color.FromArgb(230, 180, 90), (float)(11 * z))) for (int i = 0; i + 4 <= n; i += 4) g.DrawLine(S[Id[i]].Bend ? p2 : p1, px(i), px(i + 4)); for (double w = 0; w < all; w += 100) { int i = (int)((w + start) / all * n) % n; var q = px(i); g.FillEllipse(Brushes.White, q.X - 2, q.Y - 2, 4, 4); g.DrawString(w.ToString("F0", CI), f, Brushes.White, q.X + 7, q.Y - 7); } b.Save(map, System.Drawing.Imaging.ImageFormat.Png); }
        }
        return o.ToString();
    }
}
"@
# straight <metres> <fixed|free> name    bend <radius> <degrees, to the right above zero> name
$plan = @"
straight 330 fixed The Doorstep
bend 52 90 First Regret
straight 470 fixed Loops of Death
bend 25 -180 Hairpin of No Return
straight 170 fixed breath
bend 42 540 The Plughole
straight 330 fixed The Corkscrews
bend 46 -62 Ribbon left
bend 46 124 Ribbon right
bend 46 -62 Ribbon left
straight 60 fixed breath
bend 50 90 Edge
straight 820 fixed The Drop
bend 66 180 The Wall
straight 120 free breath
bend 30 -90 Elbow
straight 90 fixed climb
bend 40 70 Slalom
bend 40 -140 Slalom
bend 40 140 Slalom
bend 40 -70 Slalom
straight 200 free Stairway to Aurora
bend 56 90 Home
"@
[Sky]::Make($plan, "$root\Content\Data\rings\aurora.txt", $Map, 95)
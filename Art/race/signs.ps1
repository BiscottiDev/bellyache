# Paints everything that is written beside a circuit into one picture: Art\textures\T_race.png, and says in Content\Data\signs.txt what is where.
# The names of corners and short cuts are read from Source\Tip\Belly\BellyLevels.cpp. Afterwards: import with -run=TipImport -only=tex -name=T_race
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
Add-Type -ReferencedAssemblies System.Drawing @"
using System; using System.Collections.Generic; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Imaging; using System.IO; using System.Text;
public static class Painter
{
	const int Cw = 512, Ch = 64, Nx = 8, Ny = 64;
	static Bitmap Bmp = new Bitmap(Cw * Nx, Ch * Ny, PixelFormat.Format32bppArgb);
	static bool[,] Used = new bool[Nx, Ny];
	static StringBuilder Index = new StringBuilder();
	static Color Hex(int c) { return Color.FromArgb(255, (c >> 16) & 255, (c >> 8) & 255, c & 255); }
	static Rectangle Place(string key, int w, int h)
	{
		for (int y = 0; y + h <= Ny; ++y) for (int x = 0; x + w <= Nx; ++x)
		{
			bool free = true;
			for (int a = 0; a < w; ++a) for (int b = 0; b < h; ++b) free &= !Used[x + a, y + b];
			if (!free) continue;
			for (int a = 0; a < w; ++a) for (int b = 0; b < h; ++b) Used[x + a, y + b] = true;
			Index.Append(x + "|" + y + "|" + w + "|" + h + "|" + key + "\n");
			return new Rectangle(x * Cw, y * Ch, w * Cw, h * Ch);
		}
		throw new Exception("no room for " + key);
	}
	/** Fills a box with a text as large as it gets; it may be squeezed a little */
	static void Text(Graphics g, string s, string font, FontStyle style, RectangleF box, Brush b, float lean, Pen rim)
	{
		using (GraphicsPath p = new GraphicsPath(FillMode.Winding))
		{
			using (FontFamily f = new FontFamily(font)) p.AddString(s, f, (int)style, 100, new PointF(0, 0), StringFormat.GenericTypographic);
			RectangleF r = p.GetBounds();
			// capitals and what hangs below the line keep their size: measured with the same letters everywhere
			using (GraphicsPath q = new GraphicsPath()) { using (FontFamily f = new FontFamily(font)) q.AddString("HXg", f, (int)style, 100, new PointF(0, 0), StringFormat.GenericTypographic); RectangleF t = q.GetBounds(); bool low = s.IndexOfAny("gjpqy,;Q()".ToCharArray()) >= 0; RectangleF cap; using (GraphicsPath c = new GraphicsPath()) { using (FontFamily f = new FontFamily(font)) c.AddString("HX", f, (int)style, 100, new PointF(0, 0), StringFormat.GenericTypographic); cap = c.GetBounds(); } r = new RectangleF(r.X, Math.Min(r.Y, cap.Y), r.Width, 0) { Height = (low ? Math.Max(t.Bottom, r.Bottom) : Math.Max(cap.Bottom, r.Bottom)) - Math.Min(r.Y, cap.Y) }; }
			float ky = box.Height / r.Height, kx = Math.Min(ky * 1.12f, box.Width / r.Width);
			if (kx < ky * 0.70f) ky = kx / 0.70f;
			using (Matrix m = new Matrix())
			{
				m.Translate(box.X + box.Width / 2, box.Y + box.Height / 2);
				m.Multiply(new Matrix(1, 0, -lean, 1, 0, 0));
				m.Scale(kx, ky);
				m.Translate(-(r.X + r.Width / 2), -(r.Y + r.Height / 2));
				p.Transform(m);
			}
			if (rim != null) { rim.LineJoin = LineJoin.Round; g.DrawPath(rim, p); }
			g.FillPath(b, p);
		}
	}
	static void Cell(string key, int w, int h, Action<Graphics, RectangleF> paint)
	{
		Rectangle r = Place(key, w, h);
		using (Graphics g = Graphics.FromImage(Bmp))
		{
			g.SmoothingMode = SmoothingMode.AntiAlias; g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality;
			g.SetClip(r); g.TranslateTransform(r.X, r.Y);
			paint(g, new RectangleF(0, 0, r.Width, r.Height));
		}
	}
	static void Fill(Graphics g, int c, float x, float y, float w, float h) { using (Brush b = new SolidBrush(Hex(c))) g.FillRectangle(b, x, y, w, h); }
	static void Slant(Graphics g, int c, float x, float w, float h, float lean) { using (Brush b = new SolidBrush(Hex(c))) g.FillPolygon(b, new PointF[] { new PointF(x + lean, 0), new PointF(x + w + lean, 0), new PointF(x + w - lean, h), new PointF(x - lean, h) }); }
	static RectangleF In(RectangleF r, float x, float y) { return new RectangleF(r.X + x, r.Y + y, r.Width - 2 * x, r.Height - 2 * y); }

	public static void Corner(string name)
	{
		Cell("place:" + name, 1, 1, (g, r) =>
		{
			Fill(g, 0xf4f6f8, 0, 0, r.Width, r.Height);
			Fill(g, 0xd2202a, 0, 0, r.Width, 5); Fill(g, 0xd2202a, 0, r.Height - 5, r.Width, 5);
			using (Brush b = new SolidBrush(Hex(0x0b2748))) Text(g, name, "Bahnschrift SemiBold", FontStyle.Regular, In(r, 18, 13), b, 0, null);
		});
	}
	public static void Cut(string name)
	{
		Cell("cut:" + name, 1, 1, (g, r) =>
		{
			Fill(g, 0xff7a00, 0, 0, r.Width, r.Height);
			for (int i = 0; i < 3; ++i) { Slant(g, 0x111111, 8 + i * 15, 7, r.Height, 9); Slant(g, 0x111111, r.Width - 15 - i * 15, 7, r.Height, 9); }
			using (Brush b = new SolidBrush(Hex(0x101010))) Text(g, name.ToUpperInvariant(), "Impact", FontStyle.Regular, In(r, 66, 12), b, 0.12f, null);
		});
	}
	public static void Speed(int kmh)
	{
		string[] or = { "OR SWIM", "OR REGRET", "OR ELSE", "OR FLY LESS" };
		Cell("kmh:" + kmh, 1, 1, (g, r) =>
		{
			Fill(g, 0x101216, 0, 0, r.Width, r.Height);
			using (Brush b = new SolidBrush(Hex(0xffd21e))) Text(g, kmh + " KM/H " + or[(kmh / 10) % or.Length], "Bahnschrift SemiBold Condensed", FontStyle.Regular, In(r, 20, 12), b, 0, null);
		});
	}
	static int Count = 0;
	/** deco: 0 plain, 1 slanted ends, 2 lines above and below, 3 half and half, 4 dots, 5 border */
	static Dictionary<string, int> Locals = new Dictionary<string, int>();
	/** One that hangs only in one kind of place */
	public static void Local(string place, string text, string font, int style, int back, int ink, int extra, int deco, double lean, double rim)
	{
		int n; Locals.TryGetValue(place, out n); Locals[place] = n + 1;
		Ad("local:" + place + ":" + n, text, font, style, back, ink, extra, deco, lean, rim);
	}
	public static void Ad(string text, string font, int style, int back, int ink, int extra, int deco, double lean, double rim) { Ad("ad:" + Count++, text, font, style, back, ink, extra, deco, lean, rim); }
	static void Ad(string key, string text, string font, int style, int back, int ink, int extra, int deco, double lean, double rim)
	{
		Cell(key, 1, 1, (g, r) =>
		{
			Fill(g, back, 0, 0, r.Width, r.Height);
			float side = 14;
			if (deco == 1) { for (int i = 0; i < 3; ++i) { Slant(g, extra, 6 + i * 17, 8, r.Height, 10); Slant(g, extra, r.Width - 14 - i * 17, 8, r.Height, 10); } side = 66; }
			if (deco == 2) { Fill(g, extra, 0, 4, r.Width, 4); Fill(g, extra, 0, r.Height - 8, r.Width, 4); }
			if (deco == 3) using (Brush b = new SolidBrush(Hex(extra))) g.FillPolygon(b, new PointF[] { new PointF(0, 0), new PointF(r.Width, 0), new PointF(0, r.Height) });
			if (deco == 4) { using (Brush b = new SolidBrush(Hex(extra))) for (int i = 0; i < 2; ++i) for (int k = 0; k < 2; ++k) g.FillEllipse(b, i == 0 ? 10 : r.Width - 46, 14, 36, 36); side = 58; }
			if (deco == 5) using (Pen p = new Pen(Hex(extra), 5)) g.DrawRectangle(p, 5, 5, r.Width - 10, r.Height - 10);
			using (Brush b = new SolidBrush(Hex(ink))) using (Pen p = new Pen(Hex(extra), (float)rim)) Text(g, text, font, (FontStyle)style, In(r, side, deco == 2 || deco == 5 ? 15 : 10), b, (float)lean, rim > 0 ? p : null);
		});
	}
	static int Sheet = 0;
	/** An old sheet, a broad brush, and nobody who can spell. Letters sit a little crooked */
	public static void Banner(string text, int back, int ink, double seed)
	{
		Cell("fan:" + Sheet++, 1, 1, (g, r) =>
		{
			Fill(g, back, 0, 0, r.Width, r.Height);
			Random d = new Random((int)seed);
			// folds in the cloth
			for (int i = 0; i < 9; ++i) { float x = (float)(d.NextDouble() * r.Width); using (LinearGradientBrush b = new LinearGradientBrush(new RectangleF(x - 1, 0, 34, r.Height), Color.FromArgb(38, 0, 0, 0), Color.FromArgb(0, 0, 0, 0), 0f)) g.FillRectangle(b, x, 0, 32, r.Height); }
			string[] fonts = { "Segoe Print", "Comic Sans MS", "Ink Free" };
			using (Brush b = new SolidBrush(Hex(ink))) Text(g, text, fonts[Sheet % 2], FontStyle.Bold, In(r, 14, 9), b, (float)(d.NextDouble() * 0.12 - 0.06), null);
			// paint runs
			using (Pen p = new Pen(Hex(ink), 2.2f)) for (int i = 0; i < 7; ++i) { float x = 26 + (float)(d.NextDouble() * (r.Width - 52)), y = 34 + (float)(d.NextDouble() * 10); Color c = Bmp.GetPixel((int)Math.Min(Bmp.Width - 1, g.Transform.OffsetX + x), (int)Math.Min(Bmp.Height - 1, g.Transform.OffsetY + y)); if (Math.Abs(c.R - ((ink >> 16) & 255)) < 40 && Math.Abs(c.G - ((ink >> 8) & 255)) < 40) g.DrawLine(p, x, y, x, y + 8 + (float)(d.NextDouble() * 14)); }
		});
	}
	public static void Rest()
	{
		foreach (int dir in new int[] { 1, -1 })
			Cell(dir > 0 ? "chevron:right" : "chevron:left", 1, 1, (g, r) =>
			{
				Fill(g, 0xd0141c, 0, 0, r.Width, r.Height);
				using (Brush b = new SolidBrush(Hex(0xf6f6f4)))
					for (int i = 0; i < 4; ++i)
					{
						float x = 64 + i * 128, k = 26 * dir, w = 34 * dir;
						g.FillPolygon(b, new PointF[] { new PointF(x - k - w / 2, 4), new PointF(x - k + w / 2, 4), new PointF(x + k + w / 2, 32), new PointF(x - k + w / 2, 60), new PointF(x - k - w / 2, 60), new PointF(x + k - w / 2, 32) });
					}
			});
		Cell("hazard", 1, 1, (g, r) => { Fill(g, 0xffc400, 0, 0, r.Width, r.Height); for (int i = -1; i < 9; ++i) Slant(g, 0x15161a, i * 64 + 16, 32, r.Height, 16); });
		Cell("plain:0", 1, 1, (g, r) => { Fill(g, 0xeef2f6, 0, 0, r.Width, r.Height); Fill(g, 0x1c62c8, 0, 10, r.Width, 18); });
		Cell("plain:1", 1, 1, (g, r) => { for (int i = 0; i < 4; ++i) { Fill(g, 0xd41c22, i * 128, 0, 64, r.Height); Fill(g, 0xf0f2f2, i * 128 + 64, 0, 64, r.Height); } });
		Cell("plain:2", 1, 1, (g, r) => { Fill(g, 0x123a86, 0, 0, r.Width, r.Height); Fill(g, 0xf2f4f6, 0, 8, r.Width, 7); Fill(g, 0xffc21a, 0, 19, r.Width, 5); });
		// a guard rail that has been hit by many
		Cell("plain:3", 1, 1, (g, r) =>
		{
			for (int y = 0; y < 64; ++y) { double k = 0.62 + 0.30 * Math.Sin(y / 64.0 * Math.PI * 4.0 + 0.6); int c = (int)(255 * Math.Max(0.16, Math.Min(0.95, k))); using (Pen p = new Pen(Color.FromArgb(255, (int)(c * 0.92), (int)(c * 0.96), c))) g.DrawLine(p, 0, y, r.Width, y); }
			for (int i = 0; i < 4; ++i) { Fill(g, 0x5a626c, 30 + i * 128, 0, 4, 64); using (Brush b = new SolidBrush(Hex(0x3a4048))) { g.FillEllipse(b, 44 + i * 128, 12, 8, 8); g.FillEllipse(b, 44 + i * 128, 44, 8, 8); } }
		});
	}
	public static void Big()
	{
		Cell("start", 2, 2, (g, r) =>
		{
			Fill(g, 0xc9141c, 0, 0, r.Width, r.Height);
			for (int x = 0; x < 6; ++x) for (int y = 0; y < 4; ++y) { int c = (x + y) % 2 == 0 ? 0xf6f6f4 : 0x101014; Fill(g, c, x * 32, y * 32, 32, 32); Fill(g, c, r.Width - 32 - x * 32, y * 32, 32, 32); }
			using (Brush b = new SolidBrush(Color.White)) Text(g, "START / FINISH", "Impact", FontStyle.Regular, new RectangleF(212, 24, r.Width - 424, r.Height - 48), b, 0.10f, null);
		});
		Cell("checkpoint", 2, 2, (g, r) =>
		{
			Fill(g, 0x0a4fae, 0, 0, r.Width, r.Height);
			for (int i = 0; i < 4; ++i) { Slant(g, i % 2 == 0 ? 0xffc21a : 0xf4f6f8, 26 + i * 34, 17, r.Height, 18); Slant(g, i % 2 == 0 ? 0xffc21a : 0xf4f6f8, r.Width - 43 - i * 34, 17, r.Height, 18); }
			using (Brush b = new SolidBrush(Color.White)) Text(g, "CHECKPOINT", "Impact", FontStyle.Regular, new RectangleF(180, 24, r.Width - 360, r.Height - 48), b, 0.10f, null);
		});
		Cell("bellyache", 2, 2, (g, r) =>
		{
			Fill(g, 0x0b1f3f, 0, 0, r.Width, r.Height);
			Fill(g, 0xff6a13, 0, 108, r.Width, 8);
			using (Brush b = new SolidBrush(Hex(0xffb81c))) using (Pen p = new Pen(Hex(0xc23a00), 9)) Text(g, "BELLYACHE", "Impact", FontStyle.Regular, new RectangleF(230, 16, r.Width - 460, 82), b, 0.16f, p);
		});
		Cell("beans", 1, 2, (g, r) =>
		{
			Fill(g, 0x0f7f8c, 0, 0, r.Width, r.Height);
			Fill(g, 0xffd34d, 0, 0, r.Width, 12); Fill(g, 0xffd34d, 0, r.Height - 12, r.Width, 12);
			using (Brush b = new SolidBrush(Hex(0xc2261c))) g.FillEllipse(b, 70, 14, r.Width - 140, r.Height - 28);
			using (Brush b = new SolidBrush(Color.White)) Text(g, "BEANS", "Impact", FontStyle.Regular, new RectangleF(140, 28, r.Width - 280, 48), b, 0.08f, null);
			using (Brush b = new SolidBrush(Hex(0xffd34d))) Text(g, "MAY CONTAIN WIND", "Bahnschrift SemiBold", FontStyle.Regular, new RectangleF(160, 86, r.Width - 320, 16), b, 0, null);
		});
	}
	public static string Save(string file)
	{
		Bmp.Save(file, ImageFormat.Png);
		return Index.ToString();
	}
}
"@
$src = [IO.File]::ReadAllText("$root\Source\Tip\Belly\BellyLevels.cpp")
$plain = { param($s) [regex]::Unescape($s) }
[Painter]::Big()
[Painter]::Rest()
$ads = @(
	@('HERRING OIL', 'Impact', 0, 0x1a1a1a, 0xffc61a, 0xd6202a, 1, 0.14, 0), @('BELLY-LUBE 5W-ICE', 'Impact', 0, 0xffd21e, 0x14161a, 0xd6202a, 2, 0.14, 0), @('Fish & Slips', 'Georgia', 3, 0x0e5a3c, 0xfff3d6, 0xe8b64a, 5, 0, 0),
	@('NO FEAR, NO FEET', 'Arial Black', 0, 0x0c0c0e, 0xffffff, 0xd6202a, 0, 0.10, 0), @('Krill Crunch', 'Comic Sans MS', 1, 0xff4f9a, 0xffffff, 0x7a0f45, 0, 0, 7), @('SQUID PRO QUO - ATTORNEYS', 'Georgia', 1, 0xf3efe4, 0x20304a, 0x20304a, 5, 0, 0),
	@('GARY''S USED SLEDS', 'Impact', 0, 0xd6202a, 0xffe14a, 0x7a0a10, 0, 0.12, 6), @('beans. more beans.', 'Segoe UI Black', 0, 0x0f7f8c, 0xffffff, 0xffd34d, 2, 0, 0), @('WADDLE INSURANCE', 'Franklin Gothic Medium', 0, 0xf5f7fa, 0x0c4da2, 0x0c4da2, 2, 0, 0),
	@('SEAL OF APPROVAL', 'Arial Black', 0, 0x123a86, 0xffffff, 0xffc21a, 4, 0, 0), @('KNEES? NEVER HEARD OF THEM', 'Impact', 0, 0xf4f6f8, 0x121418, 0xd6202a, 0, 0, 0), @('FROZEN ASSETS BANK', 'Georgia', 1, 0x10243f, 0xe9c46a, 0xe9c46a, 5, 0, 0),
	@('SLIPPERY WHEN ALWAYS', 'Bahnschrift SemiBold', 0, 0xffc400, 0x111111, 0x111111, 5, 0, 0), @('The Daily Squawk', 'Georgia', 1, 0xf6f4ee, 0x111111, 0x999999, 2, 0, 0), @('POLAR TYRES - FOR THOSE WITH LEGS', 'Bahnschrift SemiBold Condensed', 0, 0x16181c, 0xffffff, 0xff6a13, 2, 0.1, 0),
	@('OMEGA-3 MOTORSPORT', 'Impact', 0, 0xff6a13, 0xffffff, 0x122a52, 3, 0.18, 0), @('TUNA TUNES 98.6 FM', 'Trebuchet MS', 1, 0x6a2fb5, 0xfff04a, 0x3a1470, 0, 0.08, 7), @('LOST: MY DIGNITY. REWARD: FISH', 'Segoe Print', 1, 0xfbf7e8, 0x2a2a2a, 0xbbb39a, 5, 0, 0),
	@('CHILL PILLS', 'Arial Black', 0, 0x28b7d6, 0xffffff, 0x0b6f8c, 0, 0, 7), @('EAT MORE KRILL', 'Impact', 0, 0x1b8a3a, 0xffffff, 0x0c5a22, 1, 0.12, 0), @('SNOW PROBLEM PLUMBING', 'Bahnschrift SemiBold', 0, 0x0a63c9, 0xffffff, 0xffc21a, 2, 0, 0),
	@('BRENDA FOR PRESIDENT', 'Franklin Gothic Medium', 0, 0xb5122a, 0xffffff, 0x14306e, 3, 0, 0), @('Eggs-treme Delivery', 'Trebuchet MS', 3, 0xfff1c9, 0xd35400, 0xd35400, 2, 0.05, 0), @('HATS BY PAT', 'Georgia', 1, 0x2b2b2b, 0xf0e3c2, 0xf0e3c2, 4, 0, 0),
	@('WARM BEER, COLD FEET', 'Arial Black', 0, 0x7a3e12, 0xffe9bf, 0x3f1d05, 0, 0, 6), @('IF YOU CAN READ THIS, STEER', 'Bahnschrift SemiBold Condensed', 0, 0xf4f6f8, 0xc9141c, 0xc9141c, 5, 0, 0), @('MIND THE SEAL', 'Bahnschrift SemiBold', 0, 0x0b2748, 0xffffff, 0xd2202a, 2, 0, 0),
	@('UNCLE FLO''S ICE CUBES - NOW COLDER', 'Trebuchet MS', 1, 0xdff4ff, 0x0b5f92, 0x0b5f92, 5, 0, 0), @('PROFESSIONAL FALLING SINCE TUESDAY', 'Bahnschrift SemiBold Condensed', 0, 0x202a36, 0xffc21a, 0xffc21a, 2, 0, 0), @('FLIPPERTON WATCHES', 'Georgia', 1, 0x0b3b2e, 0xe9d9a6, 0xe9d9a6, 2, 0, 0)
)
foreach ($a in $ads) { [Painter]::Ad($a[0], $a[1], $a[2], $a[3], $a[4], $a[5], $a[6], $a[7], $a[8]) }
$local = @(
	@('1', 'DO NOT LICK THE WALLS', 'Bahnschrift SemiBold', 0, 0xffffff, 0xc9141c, 0xc9141c, 5, 0, 0), @('1', 'MAMMOTH REMOVAL SINCE 9000 BC', 'Georgia', 1, 0x5a3a22, 0xf7e6c4, 0xf7e6c4, 5, 0, 0), @('1', 'TITANIC TOURS - THIS TIME FOR SURE', 'Bahnschrift SemiBold Condensed', 0, 0x0b1f3f, 0xffd98a, 0xffd98a, 2, 0, 0),
	@('1', 'STALACTITE INSURANCE', 'Franklin Gothic Medium', 0, 0xe9f7ff, 0x0a4f86, 0x1aa0d8, 3, 0, 0), @('1', 'ICE CUBES: TAKE ONE WALL', 'Impact', 0, 0x18b4e6, 0xffffff, 0x07536f, 0, 0.10, 6), @('1', 'INTERIOR DESIGN BY WATER', 'Georgia', 3, 0xf4f1e8, 0x22506a, 0x22506a, 2, 0, 0),
	@('2', 'LAVA LOANS - HOT RATES', 'Impact', 0, 0xff4a0a, 0xfff0a0, 0x6a1200, 0, 0.12, 6), @('2', 'MEDIUM RARE STEAKHOUSE', 'Georgia', 1, 0x3a0f0c, 0xf2c078, 0xf2c078, 5, 0, 0), @('2', 'SUNSCREEN FACTOR 5000', 'Arial Black', 0, 0xffd21e, 0xc2300a, 0xffffff, 0, 0, 6),
	@('2', 'VOLCANO VIEW FLATS - SELLING FAST', 'Bahnschrift SemiBold Condensed', 0, 0xf4f6f8, 0x8a2410, 0xff6a13, 2, 0, 0), @('2', 'MELTDOWN ICE REPAIRS', 'Bahnschrift SemiBold', 0, 0x0a63c9, 0xffffff, 0xff6a13, 3, 0, 0), @('2', 'ASH & CARRY', 'Impact', 0, 0x2b2b2e, 0xffb81c, 0xd6202a, 1, 0.12, 0),
	@('3', 'ATLANTIS HOMES - SLIGHTLY DAMP', 'Georgia', 1, 0xf3efe4, 0x0b5f72, 0x0b5f72, 5, 0, 0), @('3', 'HOLD YOUR BREATH', 'Impact', 0, 0xffd21e, 0x0c2a44, 0x0c2a44, 2, 0.10, 0), @('3', 'SHARK DENTAL CARE', 'Arial Black', 0, 0xffffff, 0x0a7fa8, 0xd6202a, 0, 0, 0),
	@('3', 'POSEIDON PLUMBING', 'Georgia', 1, 0x0e3f5c, 0xf0d78c, 0xf0d78c, 2, 0, 0), @('3', 'CRAB CABS - SIDEWAYS ONLY', 'Trebuchet MS', 1, 0xe2452c, 0xffffff, 0x7a1a0c, 1, 0, 0), @('3', 'LOST ANCHOR? CALL US', 'Bahnschrift SemiBold', 0, 0x10243f, 0xffffff, 0xff6a13, 5, 0, 0),
	@('4', 'MOON CHEESE CO.', 'Impact', 0, 0xffcf3a, 0x6a3a00, 0xffffff, 0, 0.10, 5), @('4', 'OXYGEN: BUY TWO, BREATHE ONE', 'Bahnschrift SemiBold Condensed', 0, 0x0f1c3a, 0x8fe3ff, 0x8fe3ff, 2, 0, 0), @('4', 'HOUSTON PROBLEM SOLVING', 'Franklin Gothic Medium', 0, 0xf4f6f8, 0x123a86, 0xc9141c, 2, 0, 0),
	@('4', 'LOW GRAVITY DIET: LOSE 83%', 'Arial Black', 0, 0xff4f9a, 0xffffff, 0x7a0f45, 0, 0, 5), @('4', 'DARK SIDE LIGHT BULBS', 'Bahnschrift SemiBold', 0, 0x111114, 0xfff3a0, 0x55555a, 5, 0, 0), @('4', 'ONE SMALL STEP SHOES', 'Georgia', 1, 0xe8e8ec, 0x2a2a32, 0x2a2a32, 2, 0, 0),
	@('5', 'PARACHUTES - NO RETURNS YET', 'Impact', 0, 0xff6a13, 0xffffff, 0x7a2400, 0, 0.08, 6), @('5', 'CLOUD STORAGE', 'Arial Black', 0, 0xdff4ff, 0x1b6fb8, 0x1b6fb8, 5, 0, 0), @('5', 'AURORA ELECTRIC', 'Impact', 0, 0x0b2a2c, 0x5cffb0, 0x8a4cff, 1, 0.12, 0),
	@('5', 'GRAVITY LAWYERS - WE APPEAL', 'Georgia', 1, 0x1d1430, 0xe9d9ff, 0xe9d9ff, 5, 0, 0), @('5', 'LOOK DOWN FOR SPECIAL OFFERS', 'Bahnschrift SemiBold', 0, 0xf4f6f8, 0x6a2fb5, 0x6a2fb5, 2, 0, 0)
)
foreach ($a in $local) { [Painter]::Local($a[0], $a[1], $a[2], $a[3], $a[4], $a[5], $a[6], $a[7], $a[8], $a[9]) }
$sheets = @('GO BRENDA GO', 'WE CAME FOR THE SNACKS', 'HONK IF YOU ARE COLD', 'MY SON IS THE SLOW ONE', 'FASTER, GARY. PLEASE.', 'BEANS 4 EVER', 'IS THIS THE QUEUE?', 'MARRY ME, CAPTAIN FLOPS', 'I CAN SEE MY HOUSE', 'TURN! TURN! TURN!',
	'BELLY FIRST, THINK LATER', 'TODAY IS LAUNDRY DAY', 'HI MUM, STILL COLD', 'NICE HAT, LOSER', 'UNCLE FLO OWES ME A FISH', 'WADDLE HARDER', 'THIS SIDE UP', 'SEND BLANKETS')
$inks = @(@(0xf4f1e6, 0xc01820), @(0xe9eef4, 0x123a86), @(0xfff0b8, 0x20242c), @(0xf6f6f4, 0x0f6a34), @(0xffd9e4, 0x8a1050), @(0x2a5caa, 0xffffff), @(0xc92a22, 0xfff3d0))
for ($i = 0; $i -lt $sheets.Count; $i++) { $k = $inks[($i * 3 + 1) % $inks.Count]; [Painter]::Banner($sheets[$i], $k[0], $k[1], $i * 77 + 5) }
$seen = @{}
foreach ($m in [regex]::Matches($src, 'T\.Place\(\d+, TEXT\("((?:[^"\\]|\\.)*)"\)')) { $n = & $plain $m.Groups[1].Value; if (-not $seen[$n]) { $seen[$n] = 1; [Painter]::Corner($n) } }
foreach ($m in [regex]::Matches($src, 'T\.Cut\(TEXT\("((?:[^"\\]|\\.)*)"\)')) { [Painter]::Cut((& $plain $m.Groups[1].Value)) }
for ($k = 60; $k -le 320; $k += 10) { [Painter]::Speed($k) }
New-Item -ItemType Directory -Force "$root\Art\textures" | Out-Null
$index = [Painter]::Save("$root\Art\textures\T_race.png")
[IO.File]::WriteAllText("$root\Content\Data\signs.txt", $index, (New-Object Text.UTF8Encoding $false))
"$(($index -split "`n").Count - 1) signs"
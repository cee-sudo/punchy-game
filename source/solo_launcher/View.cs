// SPDX-License-Identifier: GPL-3.0-only
// The launcher's window as a picture, dot by dot, in the manner of Windows 98: letters (read from the old font file Windows still has),
// edges, buttons, the turning globe. Launcher.cs says what is on it.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Windows.Media;
using System.Windows.Media.Imaging;

// The letters of one height: each a small grid of dots
class Letters {
    public int High;
    readonly Dictionary<char, bool[,]> all = new Dictionary<char, bool[,]>();
    public bool[,] this[char c] { get { bool[,] g; return all.TryGetValue(c, out g) || all.TryGetValue('?', out g) ? g : new bool[1, High]; } }

    static readonly Dictionary<int, Letters> made = new Dictionary<int, Letters>();
    public static Letters Of(int high) {
        Letters one;
        if (made.TryGetValue(high, out one)) return one;
        try { Read(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Fonts), "sserife.fon")); } catch (Exception) { }
        if (!made.TryGetValue(high, out one)) made[high] = one = Drawn(high);
        return one;
    }
    // (a 16-bit program with fonts in it)
    static void Read(string file) {
        byte[] b = File.ReadAllBytes(file);
        Func<int, int> two = at => b[at] | b[at + 1] << 8;
        int ne = two(60) | two(62) << 16, t = ne + two(ne + 36), shift = two(t);
        for (t += 2; two(t) != 0; ) {
            int kind = two(t), many = two(t + 2);
            t += 8;
            for (int i = 0; i < many; i++, t += 12) {
                if (kind != 0x8008) continue;
                int f = two(t) << shift, high = two(f + 88);
                bool old = two(f) == 0x200;
                if (made.ContainsKey(high)) continue;
                var one = new Letters { High = high };
                for (int c = b[f + 95]; c <= b[f + 96]; c++) {
                    int e = f + (old ? 118 : 148) + (c - b[f + 95]) * (old ? 4 : 6), wide = two(e), p = f + (old ? two(e + 2) : two(e + 2) | two(e + 4) << 16);
                    var g = new bool[Math.Max(1, wide), high];
                    for (int y = 0; y < high; y++) for (int x = 0; x < wide; x++) g[x, y] = (b[p + x / 8 * high + y] >> (7 - x % 8) & 1) != 0;
                    one.all[(char)c] = g;
                }
                made[high] = one;
            }
        }
    }
    // (a Windows without that file: the same letters from the newer one, drawn without grey)
    static Letters Drawn(int high) {
        var one = new Letters { High = high };
        using (var font = new System.Drawing.Font("Microsoft Sans Serif", high * 0.83f, System.Drawing.GraphicsUnit.Pixel))
        using (var on = new System.Drawing.Bitmap(high * 2, high))
        using (var draw = System.Drawing.Graphics.FromImage(on)) {
            draw.TextRenderingHint = System.Drawing.Text.TextRenderingHint.SingleBitPerPixelGridFit;
            var way = System.Drawing.StringFormat.GenericTypographic;
            way.FormatFlags |= System.Drawing.StringFormatFlags.MeasureTrailingSpaces;
            for (char c = ' '; c < 256; c++) {
                draw.Clear(System.Drawing.Color.White);
                draw.DrawString(c.ToString(), font, System.Drawing.Brushes.Black, 0, 0, way);
                int wide = Math.Max(1, Math.Min(on.Width, (int)Math.Round(draw.MeasureString(c.ToString(), font, 999, way).Width)));
                var g = new bool[wide, high];
                for (int y = 0; y < high; y++) for (int x = 0; x < wide; x++) g[x, y] = on.GetPixel(x, y).R < 128;
                one.all[c] = g;
            }
        }
        return one;
    }
}

class Picture {
    public readonly int W, H;
    public readonly int[] Dots;
    int left, top, right, bottom; // (nothing is drawn outside these)
    public const int Body = 20; // (the height of what is read)
    public const int Face = 0xC0C0C0, Light = 0xDFDFDF, White = 0xFFFFFF, Dark = 0x808080, Black = 0;

    public Picture(int w, int h) { W = w; H = h; Dots = new int[w * h]; Within(); }
    public static Picture From(string file) { // (a dot that is clear: -1)
        BitmapSource of;
        using (var at = File.OpenRead(file)) of = new FormatConvertedBitmap(BitmapDecoder.Create(at, BitmapCreateOptions.None, BitmapCacheOption.OnLoad).Frames[0], PixelFormats.Bgra32, null, 0);
        var one = new Picture(of.PixelWidth, of.PixelHeight);
        of.CopyPixels(one.Dots, one.W * 4, 0);
        for (int i = 0; i < one.Dots.Length; i++) one.Dots[i] = (one.Dots[i] >> 24 & 255) < 128 ? -1 : one.Dots[i] & 0xFFFFFF;
        return one;
    }
    public void Within() { Within(0, 0, W - 1, H - 1); }
    public void Within(int x0, int y0, int x1, int y1) { left = Math.Max(0, x0); top = Math.Max(0, y0); right = Math.Min(W - 1, x1); bottom = Math.Min(H - 1, y1); }
    public void Dot(int x, int y, int c) { if (x >= left && x <= right && y >= top && y <= bottom) Dots[y * W + x] = c; }
    public void Fill(int x0, int y0, int x1, int y1, int c) { for (int y = Math.Max(y0, top); y <= Math.Min(y1, bottom); y++) for (int x = Math.Max(x0, left); x <= Math.Min(x1, right); x++) Dots[y * W + x] = c; }
    public void Line(double ax, double ay, double bx, double by, int c) {
        int x = (int)Math.Round(ax), y = (int)Math.Round(ay), X = (int)Math.Round(bx), Y = (int)Math.Round(by), dx = Math.Abs(X - x), dy = -Math.Abs(Y - y), e = dx + dy;
        for (;;) {
            Dot(x, y, c);
            if (x == X && y == Y) return;
            int two = 2 * e;
            if (two >= dy) { e += dy; x += x < X ? 1 : -1; }
            if (two <= dx) { e += dx; y += y < Y ? 1 : -1; }
        }
    }
    public void Stamp(Picture one, int x, int y, int large = 1) { // (each of its dots so large)
        for (int v = 0; v < one.H; v++) for (int u = 0; u < one.W; u++) { int c = one.Dots[v * one.W + u]; if (c >= 0) Fill(x + u * large, y + v * large, x + u * large + large - 1, y + v * large + large - 1, c); }
    }

    // ---- Letters (bold as Windows made it: twice, a dot apart; those 20 high, whose lines are thin, three times) ----
    static int Heavy(int high, bool bold) { return !bold ? 0 : high == 20 ? 2 : 1; }
    public static int Wide(string t, int high = Body, bool bold = false) { var l = Letters.Of(high); return t.Sum(c => l[c].GetLength(0) + Heavy(high, bold)); }
    public void Text(int x, int y, string t, int c = Black, int high = Body, bool bold = false, int under = -1) {
        var l = Letters.Of(high);
        int more = Heavy(high, bold);
        for (int i = 0; i < t.Length; i++) {
            var g = l[t[i]];
            int w = g.GetLength(0);
            for (int v = 0; v < g.GetLength(1); v++) for (int u = 0; u < w; u++) if (g[u, v]) for (int k = 0; k <= more; k++) Dot(x + u + k, y + v, c);
            if (i == under) Fill(x, y + high - 1 - (high > 16 ? 1 : 0), x + w + more - 2, y + high - 1 - (high > 16 ? 1 : 0), c);
            x += w + more;
        }
    }
    public static List<string> Lines(string t, int wide) {
        var all = new List<string>();
        foreach (string part in t.Replace("\r", "").Split('\n')) {
            string line = "";
            foreach (string word in part.Split(' ')) {
                string next = line == "" ? word : line + " " + word;
                if (line != "" && Wide(next) > wide) { all.Add(line); line = word; } else line = next;
                while (Wide(line) > wide) { // (one long word, a file's place: cut where it is full)
                    int n = line.Length;
                    while (n > 1 && Wide(line.Substring(0, n)) > wide) n--;
                    all.Add(line.Substring(0, n));
                    line = line.Substring(n);
                }
            }
            all.Add(line);
        }
        return all;
    }

    // ---- What windows are made of ----
    public void Edge(int x0, int y0, int x1, int y1, int a, int b) { // (two dots thick)
        for (int i = 0; i < 2; i++, x0++, y0++, x1--, y1--) { Fill(x0, y0, x1 - 1, y0, a); Fill(x0, y0, x0, y1 - 1, a); Fill(x0, y1, x1, y1, b); Fill(x1, y0, x1, y1, b); }
    }
    public void Field(int x0, int y0, int x1, int y1, int c) { Fill(x0, y0, x1, y1, c); Edge(x0, y0, x1, y1, Dark, White); Edge(x0 + 2, y0 + 2, x1 - 2, y1 - 2, Black, Light); }
    public void Button(int x0, int y0, int x1, int y1, string t = "", bool main = false, bool down = false, bool on = true, int under = -1) {
        if (main) { Fill(x0, y0, x1, y1, Black); x0 += 2; y0 += 2; x1 -= 2; y1 -= 2; }
        Fill(x0, y0, x1, y1, Face);
        if (down) Edge(x0, y0, x1, y1, Dark, Dark);
        else { Edge(x0, y0, x1, y1, White, Black); Edge(x0 + 2, y0 + 2, x1 - 2, y1 - 2, Light, Dark); }
        if (t == "") return;
        int x = x0 + (x1 - x0 + 1 - Wide(t, Body, main)) / 2 + (down ? 2 : 0), y = y0 + (y1 - y0 + 1 - Body) / 2 + (down ? 2 : 0);
        if (!on) Text(x + 1, y + 1, t, White, Body, main);
        Text(x, y, t, on ? Black : Dark, Body, main, on ? under : -1);
    }
    public void Bar(int x0, int y, int x1, string title, int a, int b) { // (a title bar, from one colour to the other)
        for (int x = x0; x <= x1; x++) {
            double k = (x - x0) / (double)(x1 - x0);
            Func<int, int> mix = s => (int)Math.Round((a >> s & 255) + ((b >> s & 255) - (a >> s & 255)) * k) << s;
            Fill(x, y, x, y + 26, mix(16) | mix(8) | mix(0));
        }
        Text(x0 + (title.StartsWith("Welcome") ? 32 : 6), y + 4, title, White, Body, true);
    }
    public void Window(int x0, int y0, int x1, int y1) { Fill(x0, y0, x1, y1, Face); Edge(x0, y0, x1, y1, Light, Black); Edge(x0 + 2, y0 + 2, x1 - 2, y1 - 2, White, Dark); }
}

// The menus' globe: a wire ball with the coasts
class Globe {
    readonly double tilt;
    readonly List<double[][]> coast = new List<double[][]>(), net = new List<double[][]>();
    public Globe(string file) {
        var lines = File.ReadAllLines(file);
        Func<string, double> number = t => double.Parse(t, CultureInfo.InvariantCulture);
        tilt = number(lines[0]);
        foreach (string line in lines.Skip(1).Where(l => l != "")) coast.Add(line.Split(' ').Select(p => p.Split(',').Select(number).ToArray()).ToArray());
        for (int lon = -180; lon < 180; lon += 20) net.Add(Enumerable.Range(0, 31).Select(i => new double[] { lon, i * 6 - 90 }).ToArray());
        for (int lat = -60; lat <= 60; lat += 20) net.Add(Enumerable.Range(0, 61).Select(i => new double[] { i * 6 - 180, lat }).ToArray());
    }
    public void Draw(Picture on, double cx, double cy, double r, double spin, int grid, int back, int edge) {
        Func<double[], double[]> turn = p => {
            double a = (p[0] + spin) * Math.PI / 180, b = p[1] * Math.PI / 180, x = Math.Cos(b) * Math.Sin(a), y = Math.Sin(b), z = Math.Cos(b) * Math.Cos(a);
            return new[] { cx + x * r, cy - (y * Math.Cos(tilt) - z * Math.Sin(tilt)) * r, y * Math.Sin(tilt) + z * Math.Cos(tilt) };
        };
        Action<List<double[][]>, bool, int> lines = (all, front, c) => {
            foreach (var one in all) {
                double[] last = null;
                foreach (var p in one) {
                    var now = turn(p);
                    if (last != null && last[2] > 0 == front && now[2] > 0 == front) on.Line(last[0], last[1], now[0], now[1], c);
                    last = now;
                }
            }
        };
        lines(net, false, back);
        lines(net, true, grid);
        lines(coast, true, edge);
        for (int y = (int)(cy - r); y <= cy + r; y++) for (int x = (int)(cx - r); x <= cx + r; x++) { double q = (x - cx) * (x - cx) + (y - cy) * (y - cy); if (q <= r * r && q > (r - 2) * (r - 2)) on.Dot(x, y, edge); }
    }
}
